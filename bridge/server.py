"""Local voice and API service for SmartBoard."""
import argparse
import base64
import binascii
import ssl
import hmac
import hashlib
import json
import os
import re
import threading
from functools import lru_cache
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.error import HTTPError, URLError
from urllib.parse import quote, urlencode, urlsplit
from urllib.request import HTTPRedirectHandler, Request, build_opener

from commands import after_wake, command_match, literal_match, words
from player import AudioPlayer
from board_storage import BoardStorage, StorageError
from speech_session import microphone_command

CONFIG = Path(__file__).with_name("settings.json")
MAX_JSON = 6144
MAX_PCM = 320_000
DASHBOARD = Path(__file__).with_name('dashboard')
MUSIC_LOCK = threading.Lock()
MUSIC_QUEUE = []
PUBLIC_ENV = ("SMARTBOARD_API_ORIGINS", "SMARTBOARD_E5_MODEL", "SMARTBOARD_VOSK_MODEL",
              "SMARTBOARD_VOSK_SPEAKER_MODEL", "OPENAI_MODEL", "ANTHROPIC_MODEL")
PRIVATE_ENV = ("SMARTBOARD_YANDEX_HOME_TOKEN", "OPENAI_API_KEY", "ANTHROPIC_API_KEY")


def setting_value(settings, name, default=""):
    return os.environ.get(name) or settings.get("environment", {}).get(name) or default

CONFIG_LOCK = threading.RLock()
BOARD_STORAGE = None
BOARD_CONFIG = None
PLAYER = AudioPlayer()
MEDIA = Path(__file__).with_name("media")
HOME_API = "https://api.iot.yandex.net"
HOME_INFO = HOME_API + "/v1.0/user/info"
HOME_ACTIONS = HOME_API + "/v1.0/devices/actions"
HOME_DEVICE = re.compile(re.escape(HOME_API) + r"/v1\.0/devices/[A-Za-z0-9_-]{1,128}")
DEFAULT = {
    "threshold": 82, "assistant_name": "Джарвис", "voice_mode": "click", "speaker_mode": "verified",
    "actions": [
        {"name": "Проверка", "kind": "demo", "phrases": ["проверка связи", "проверь связь"]},
        {"name": "Демо-аудио", "kind": "file", "phrases": ["включи демо"], "file": "demo.wav"},
        {"name": "Поиск в Яндекс Музыке", "kind": "music",
         "phrases": ["найди песню", "включи песню", "поставь", "включи"],
         "mode": "append", "match": "prefix", "section": "music", "play": True},
        {"name": "Следующий трек", "kind": "music_next", "phrases": ["дальше", "следующий трек"],
         "section": "music", "immediate": True, "match": "prefix"},
        {"name": "Остановить звук", "kind": "stop", "phrases": ["останови музыку", "стоп музыка"],
         "section": "music", "immediate": True, "match": "prefix"},
        {"name": "Проверка Дома с Алисой", "kind": "http", "method": "GET", "url": HOME_INFO,
         "phrases": ["проверь умный дом"], "body": None},
        {"name": "Спросить ChatGPT", "kind": "openai", "section": "openai",
         "phrases": ["спроси чат джипити", "спроси chatgpt"], "mode": "append", "match": "prefix"},
        {"name": "Спросить Claude", "kind": "claude", "section": "claude",
         "phrases": ["спроси клода", "спроси claude"], "mode": "append", "match": "prefix"},
    ],
    "client_id": "", "client_secret": "", "access_token": "",
}

class RedirectDisabled(HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        return None

OPENER = build_opener(RedirectDisabled())


def read_config():
    with CONFIG_LOCK:
        if BOARD_STORAGE is not None:
            data = BOARD_CONFIG
        elif CONFIG.exists():
            data = json.loads(CONFIG.read_text(encoding="utf-8"))
        else:
            return DEFAULT.copy()
    settings = DEFAULT | data
    actions = []
    for action in settings["actions"]:
        if (action["kind"] == "music" and "mode" not in action
                and action.get("query") == "Кино Группа крови"
                and action["phrases"] == ["найди песню кино группа крови"]):
            action = DEFAULT["actions"][2] | {"play": action.get("play", True)}
        actions.append(action)
    for action in DEFAULT["actions"]:
        if action["kind"] not in ("music_next", "stop", "openai", "claude"):
            continue
        if not settings.get("configured_actions") and not any(item["kind"] == action["kind"] for item in actions):
            actions.append(action)
    return settings | {"actions": actions}


def save_config(data):
    global BOARD_CONFIG
    with CONFIG_LOCK:
        if BOARD_STORAGE is not None:
            BOARD_STORAGE.save(data)
            BOARD_CONFIG = data
            return
        temporary = CONFIG.with_suffix(".tmp")
        with open(temporary, "w", encoding="utf-8", opener=lambda p, flags: os.open(p, flags, 0o600)) as file:
            json.dump(data, file, ensure_ascii=False, indent=2)
        temporary.replace(CONFIG)


def connect_board_storage(path, key, initialize=False):
    global BOARD_CONFIG, BOARD_STORAGE
    store = BoardStorage(path, key)
    try:
        if initialize and store.request(b"INIT") != b"OK":
            raise StorageError("Не удалось подготовить LittleFS на ESP8266.")
        data = store.load()
        if data is None:
            data = read_config()
            store.save(data)
        BOARD_CONFIG, BOARD_STORAGE = data, store
    except Exception:
        store.close()
        raise


def remember_command(text):
    if BOARD_STORAGE is None or not text:
        return
    with CONFIG_LOCK:
        current = read_config()
        history = (current.get("history", []) + [text])[-12:]
        while len(history) > 1:
            try:
                BOARD_STORAGE.encode(current | {"history": history})
                break
            except StorageError:
                history.pop(0)
        save_config(current | {"history": history})


def public_settings(settings, admin=False):
    return {k: settings[k] for k in ("threshold", "actions", "client_id", "assistant_name", "speaker_mode")} | {
        "storage": "esp8266" if BOARD_STORAGE is not None else "computer",
        "has_secret": bool(settings["client_secret"]), "has_token": bool(music_token(settings))
    } | ({
        "history": settings.get("history", []),
        "accounts": {role: entry["login"] for role, entry in settings.get("accounts", {}).items()},
        "environment": {name: setting_value(settings, name) for name in PUBLIC_ENV},
        "private_set": {name: bool(setting_value(settings, name)) for name in PRIVATE_ENV},
        "environment_locked": [name for name in (*PUBLIC_ENV, *PRIVATE_ENV) if os.environ.get(name)],
    } if admin else {})


def origin(url):
    parsed = urlsplit(url)
    if (parsed.scheme not in ("http", "https") or not parsed.hostname
            or parsed.username is not None or parsed.password is not None or parsed.fragment):
        raise ValueError("Нужен HTTP(S) URL без логина и фрагмента.")
    return parsed.scheme, parsed.hostname, parsed.port or (443 if parsed.scheme == "https" else 80)


def checked_url(url):
    allowed = setting_value(read_config(), "SMARTBOARD_API_ORIGINS").split()
    if origin(url) not in {origin(item) for item in allowed}:
        raise ValueError("Добавьте адрес API в SMARTBOARD_API_ORIGINS на компьютере.")
    return url


def home_route(method, url):
    return ((method == "GET" and (url == HOME_INFO or HOME_DEVICE.fullmatch(url) is not None))
            or (method == "POST" and url == HOME_ACTIONS))


def home_capabilities(devices, field):
    return {(device["id"], capability["type"], capability["state"]["instance"]): capability["state"]
            for device in devices for capability in device[field]}


def home_request(method, url, body=None):
    if not home_route(method, url):
        raise ValueError("Неподдерживаемый запрос к Дому с Алисой.")
    token = setting_value(read_config(), "SMARTBOARD_YANDEX_HOME_TOKEN").strip()
    if not token:
        raise ValueError("Задайте SMARTBOARD_YANDEX_HOME_TOKEN на компьютере с мостом.")
    headers = {"Authorization": f"Bearer {token}", "Accept": "application/json"}
    content = None
    if method == "POST":
        try:
            requested = home_capabilities(body["devices"], "actions")
        except (KeyError, TypeError):
            raise ValueError("Укажите JSON Дома с Алисой с массивом devices и массивами actions.") from None
        if not requested:
            raise ValueError("Укажите хотя бы одно действие для устройства.")
        content = json.dumps(body, ensure_ascii=False).encode("utf-8")
        headers["Content-Type"] = "application/json"
    try:
        with OPENER.open(Request(url, data=content, method=method, headers=headers), timeout=8) as response:
            result = json.load(response)
    except HTTPError as exc:
        if exc.code in (401, 403):
            scope = "iot:view" if method == "GET" else "iot:control"
            raise ValueError(f"Дом с Алисой отклонил токен (HTTP {exc.code}). Проверьте право {scope}.") from None
        raise
    if result.get("status") != "ok":
        raise ValueError("API Дома с Алисой вернул ошибку.")
    if method == "POST":
        completed = home_capabilities(result.get("devices", []), "capabilities")
        failed = [completed.get(key, {}).get("action_result") or {} for key in requested]
        failed = [item for item in failed if item.get("status") != "DONE"]
        if failed:
            code = str(failed[0].get("error_code") or "нет подтверждения")[:80]
            raise ValueError(f"Дом с Алисой не подтвердил все действия ({code}).")
    return result


def new_settings(data, current):
    threshold = data.get("threshold")
    if type(threshold) is not int or not 0 <= threshold <= 100:
        raise ValueError("Порог должен быть целым числом от 0 до 100.")
    actions = data.get("actions")
    if not isinstance(actions, list) or len(actions) > 20:
        raise ValueError("Допустимо до 20 действий.")
    clean = []
    seen = set()
    for action in actions:
        if not isinstance(action, dict):
            raise ValueError("Неверный формат действия.")
        name, kind, phrases = (action.get(k) for k in ("name", "kind", "phrases"))
        if not isinstance(name, str) or not name.strip() or len(name) > 90 or kind not in ("demo", "music", "music_next", "stop", "http", "file", "openai", "claude"):
            raise ValueError("Проверьте имя и тип действия.")
        if not isinstance(phrases, list) or not 1 <= len(phrases) <= 10:
            raise ValueError("Нужно от 1 до 10 фраз на действие.")
        normalized = []
        for phrase in phrases:
            if not isinstance(phrase, str) or not words(phrase) or len(phrase) > 160:
                raise ValueError("Пустая или слишком длинная фраза.")
            phrase = " ".join(phrase.split())
            if tuple(words(phrase)) in seen:
                raise ValueError("Одна и та же фраза указана дважды.")
            seen.add(tuple(words(phrase)))
            normalized.append(phrase)
        item = {"name": name.strip(), "kind": kind, "phrases": normalized}
        previous = next((item for item in current["actions"]
                         if item["name"] == name.strip() and item["kind"] == kind), {})
        mode = action.get("mode", previous.get("mode", "fixed"))
        matching = action.get("match", previous.get("match", "similarity"))
        section = action.get("section", previous.get("section", ""))
        if mode not in ("append", "fixed") or matching not in ("prefix", "similarity"):
            raise ValueError("Неверный режим команды.")
        if mode == "append" and kind not in ("music", "openai", "claude"):
            raise ValueError("Этот метод не принимает текстовое дополнение.")
        if section not in ("", "music", "tv", "lights", "climate", "routines", "openai", "claude", "bridge"):
            raise ValueError("Неизвестный раздел.")
        item.update(mode=mode, match=matching, section=section,
                    immediate=mode == "fixed" and action.get("immediate", previous.get("immediate")) is True)
        if kind == "music":
            query = action.get("query")
            if mode == "fixed":
                if not isinstance(query, str) or not query.strip() or len(query) > 160:
                    raise ValueError("Укажите запрос для фиксированной музыкальной команды.")
                item["query"] = query.strip()
            item["play"] = action.get("play") is True
        if kind in ("openai", "claude") and mode == "fixed":
            prompt = action.get("prompt", "")
            if not isinstance(prompt, str) or not prompt.strip() or len(prompt) > 500:
                raise ValueError("Укажите текст запроса к агенту.")
            item["prompt"] = prompt.strip()
        if kind == "file":
            item["file"] = media_file(action.get("file")).name
        if kind == "http":
            method, url = action.get("method"), action.get("url")
            if method not in ("GET", "POST", "PUT", "PATCH", "DELETE") or not isinstance(url, str):
                raise ValueError("Проверьте HTTP-метод и URL.")
            item.update(method=method, url=url if home_route(method, url) else checked_url(url), body=action.get("body"))
        clean.append(item)
    assistant_name = data.get("assistant_name", current["assistant_name"])
    if not isinstance(assistant_name, str) or not words(assistant_name) or len(assistant_name) > 40:
        raise ValueError("Укажите имя ассистента длиной до 40 символов.")
    speaker_mode = data.get("speaker_mode", current["speaker_mode"])
    if speaker_mode not in ("verified", "one_speaker"):
        raise ValueError("Неизвестный режим проверки голоса.")
    updated = current | {"threshold": threshold, "actions": clean, "configured_actions": True,
                         "assistant_name": assistant_name.strip(), "speaker_mode": speaker_mode}
    for field in ("client_id", "client_secret", "access_token"):
        if field in data:
            value = data[field]
            if not isinstance(value, str) or len(value) > 2048 or any(c in value for c in "\r\n"):
                raise ValueError("Проверьте данные OAuth.")
            updated[field] = value.strip()
    return updated


def exchange_code(settings, code):
    if not (isinstance(code, str) and 0 < len(code) <= 1024 and settings["client_id"] and settings["client_secret"]):
        raise ValueError("Сохраните Client ID и Client Secret, затем введите код подтверждения.")
    request = Request(
        "https://oauth.yandex.ru/token",
        data=urlencode({"grant_type": "authorization_code", "code": code,
                        "client_id": settings["client_id"],
                        "client_secret": settings["client_secret"]}).encode(),
        headers={"Content-Type": "application/x-www-form-urlencoded"},
    )
    with OPENER.open(request, timeout=12) as response:
        token = json.load(response)["access_token"]
    save_config(settings | {"access_token": token})


@lru_cache(maxsize=1)
def encoder():
    from sentence_transformers import SentenceTransformer
    return SentenceTransformer(setting_value(read_config(), "SMARTBOARD_E5_MODEL", "intfloat/multilingual-e5-small"),
                               device="cpu")


@lru_cache(maxsize=8)
def phrase_vectors(phrases):
    return encoder().encode(["query: " + phrase for phrase in phrases], normalize_embeddings=True)


def match(text, actions):
    candidates = [(index, p) for index, action in enumerate(actions) for p in action["phrases"]]
    if not candidates:
        return None, 0.0
    for index, phrase in candidates:
        if text.casefold() == phrase.casefold():
            return index, 100.0
    vector = encoder().encode(["query: " + text], normalize_embeddings=True)[0]
    vectors = phrase_vectors(tuple(p for _, p in candidates))
    raw = vectors @ vector
    scores = {}
    for (index, _), score in zip(candidates, raw):
        scores[index] = max(scores.get(index, -1), float(score))
    ranked = sorted(scores.items(), key=lambda pair: pair[1], reverse=True)
    index, best = ranked[0]
    ambiguous = len(ranked) > 1 and best - ranked[1][1] < 0.02
    return (None if ambiguous else index), max(0.0, min(100.0, best * 100))


@lru_cache(maxsize=1)
def speech_model():
    from vosk import Model
    return Model(setting_value(read_config(), "SMARTBOARD_VOSK_MODEL", str(CONFIG.with_name("model-ru"))))


def transcribe(pcm):
    from vosk import KaldiRecognizer
    recognizer = KaldiRecognizer(speech_model(), 16000)
    parts = []
    for start in range(0, len(pcm), 4096):
        if recognizer.AcceptWaveform(pcm[start:start + 4096]):
            parts.append(json.loads(recognizer.Result()).get("text", ""))
    parts.append(json.loads(recognizer.FinalResult()).get("text", ""))
    return " ".join(filter(None, parts))


def media_file(name):
    if (not isinstance(name, str) or not name or len(name) > 160
            or any(char in name for char in ("/", chr(92), ":", chr(0)))
            or Path(name).suffix.lower() not in {".mp3", ".wav", ".ogg", ".flac", ".m4a"}):
        raise ValueError("Укажите имя аудиофайла в папке bridge/media, например demo.wav.")
    resolved = (MEDIA / name).resolve()
    if resolved.parent != MEDIA.resolve():
        raise ValueError("Аудиофайл должен находиться в папке bridge/media.")
    return resolved


def music_source(client, track_id):
    options = client.tracks_download_info(track_id)
    available = [item for item in (options or []) if item.codec == "mp3" and item.preview is False]
    if not available:
        return None
    selected = max(available, key=lambda item: item.bitrate_in_kbps or 0)
    source = selected.get_direct_link()
    parsed = urlsplit(source)
    if (parsed.scheme != "https" or not (parsed.hostname or "").endswith(".yandex.net")
            or parsed.username is not None or parsed.password is not None):
        return None
    return source


def music_token(settings):
    return os.environ.get("SMARTBOARD_YANDEX_MUSIC_TOKEN", "").strip() or settings["access_token"]


def search_music(query, token):
    from yandex_music import Client

    client = Client(token).init()
    found = client.search(query, type_="track")
    tracks = found.tracks.results if found and found.tracks else []
    return client, tracks


def authorize_music():
    from yandex_music import Client

    def show_code(code):
        print(f"Откройте https://oauth.yandex.ru/device и введите код: {code.user_code}", flush=True)

    token = Client().device_auth(on_code=show_code).access_token
    if not token:
        raise ValueError("Яндекс OAuth не выдал токен Музыки.")
    if os.name == "posix":
        os.umask(0o077)
    save_config(read_config() | {"access_token": token})
    print("Токен Яндекс Музыки сохранён в локальных настройках моста.", flush=True)
    return token


def check_music(token):
    from yandex_music.exceptions import NetworkError, UnauthorizedError

    if not token:
        raise ValueError("Запустите --authorize-yandex-music или укажите токен Музыки.")
    try:
        _, tracks = search_music("Кино Группа крови", token)
    except UnauthorizedError:
        raise ValueError("Яндекс Музыка отклонила токен.") from None
    except NetworkError as exc:
        detail = " (HTTP 451)" if " (451):" in str(exc) else ""
        raise ValueError(f"API Яндекс Музыки недоступен с компьютера моста{detail}.") from None
    if not tracks:
        raise ValueError("Поиск Яндекс Музыки не вернул треков.")
    print("Яндекс Музыка: поиск работает. Воспроизведение не запускалось.")


def password_digest(password, salt):
    return hashlib.pbkdf2_hmac("sha256", password, salt, 310_000).hex()


def update_accounts(settings, data):
    accounts = settings.get("accounts", {}).copy()
    for role, change in data.items():
        if role not in ("admin", "operator") or not isinstance(change, dict):
            raise ValueError("Неизвестный уровень доступа.")
        login, password = change.get("login"), change.get("password")
        if not isinstance(login, str) or not re.fullmatch(r"[a-zA-Z0-9._-]{1,32}", login):
            raise ValueError("Укажите логин латиницей длиной до 32 символов.")
        if not isinstance(password, str) or not 12 <= len(password) <= 128:
            raise ValueError("Пароль должен содержать от 12 до 128 символов.")
        salt = os.urandom(16)
        accounts[role] = {"login": login, "salt": salt.hex(), "digest": password_digest(password.encode(), salt)}
    logins = [accounts.get(role, {}).get("login", role) for role in ("admin", "operator")]
    if len(set(logins)) != len(logins):
        raise ValueError("Логины администратора и оператора должны отличаться.")
    return settings | {"accounts": accounts}


def agent_reply(kind, prompt, settings):
    provider = "OPENAI" if kind == "openai" else "ANTHROPIC"
    key = setting_value(settings, provider + "_API_KEY")
    model = setting_value(settings, provider + "_MODEL")
    if not key or not model:
        return {"ok": False, "message": f"Укажите модель и API-ключ {provider} в настройках."}
    headers = {"Content-Type": "application/json"}
    if kind == "openai":
        url = "https://api.openai.com/v1/responses"
        headers["Authorization"] = "Bearer " + key
        data = {"model": model, "input": prompt, "max_output_tokens": 400, "store": False}
    else:
        url = "https://api.anthropic.com/v1/messages"
        headers.update({"x-api-key": key, "anthropic-version": "2023-06-01"})
        data = {"model": model, "max_tokens": 400, "messages": [{"role": "user", "content": prompt}]}
    with OPENER.open(Request(url, json.dumps(data).encode(), headers=headers), timeout=30) as response:
        payload = json.load(response)
    if kind == "openai":
        parts = [part["text"] for item in payload.get("output", []) for part in item.get("content", [])
                 if part.get("type") == "output_text"]
    else:
        parts = [part["text"] for part in payload.get("content", []) if part.get("type") == "text"]
    return {"ok": bool(parts), "message": "\n".join(parts) or "Текстовый ответ не получен."}


def play_music_track(client, track):
    link = f"https://music.yandex.ru/album/{int(track.albums[0].id)}/track/{int(track.id)}"
    source = music_source(client, str(int(track.id)))
    if not source:
        return {"ok": False, "message": "Для трека не удалось получить полный MP3.", "link": link}
    return PLAYER.stream(str(track.title)[:250], source) | {"link": link}


def execute(action, settings, argument=""):
    kind = action["kind"]
    if kind == "demo":
        return {"ok": True, "message": "Связь работает."}
    if kind == "file":
        path = media_file(action["file"])
        if not path.is_file():
            return {"ok": False, "message": "Файл отсутствует в папке bridge/media."}
        return PLAYER.file(path)
    if kind == "stop":
        with MUSIC_LOCK:
            MUSIC_QUEUE.clear()
            return PLAYER.stop()
    if kind in ("openai", "claude"):
        return agent_reply(kind, argument if action.get("mode") == "append" else action["prompt"], settings)
    if kind == "music_next":
        from yandex_music.exceptions import YandexMusicError
        with MUSIC_LOCK:
            while MUSIC_QUEUE:
                client, track = MUSIC_QUEUE[0]
                try:
                    result = play_music_track(client, track)
                except YandexMusicError:
                    return {"ok": False, "message": "Яндекс Музыка не выдала следующий трек. Повторите команду."}
                del MUSIC_QUEUE[0]
                if result["ok"]:
                    return result
        return {"ok": False, "message": "В очереди поиска больше нет доступных треков."}
    if kind == "music":
        query = argument if action.get("mode") == "append" else action["query"]
        fallback = "https://music.yandex.ru/search?text=" + quote(query, safe="")
        token = music_token(settings)
        if not token:
            return {"ok": True, "message": "Откройте поиск в Яндекс Музыке. Для поиска через API добавьте токен.",
                    "link": fallback}
        from yandex_music.exceptions import NetworkError, UnauthorizedError, YandexMusicError
        try:
            client, tracks = search_music(query, token)
            if tracks and tracks[0].albums:
                track = tracks[0]
                link = f"https://music.yandex.ru/album/{int(track.albums[0].id)}/track/{int(track.id)}"
                result = {"ok": True, "message": str(track.title)[:250], "link": link}
                if action.get("play"):
                    with MUSIC_LOCK:
                        playing = play_music_track(client, track)
                        if playing["ok"]:
                            MUSIC_QUEUE[:] = [(client, other) for other in tracks[1:21] if other.albums]
                        return playing
                return result
        except UnauthorizedError:
            return {"ok": False, "message": "Яндекс Музыка отклонила запрос. Проверьте токен.",
                    "link": fallback}
        except NetworkError:
            return {"ok": False, "message": "API Яндекс Музыки недоступен с компьютера моста.", "link": fallback}
        except YandexMusicError:
            return {"ok": False, "message": "Яндекс Музыка не смогла выполнить поиск.", "link": fallback}
        return {"ok": True, "message": "Откройте результаты поиска.", "link": fallback}
    if home_route(action["method"], action["url"]):
        result = home_request(action["method"], action["url"], action["body"])
        if action["url"] == HOME_INFO:
            message = f"Дом с Алисой подключён. Устройств: {len(result['devices'])}."
        elif action["method"] == "GET":
            values = [f"{item['state']['instance']}: {item['state']['value']}"
                      for item in result.get("capabilities", []) if "state" in item]
            message = f"{result['name']}: {', '.join(values) or 'состояние недоступно'}."
        else:
            message = "Дом с Алисой подтвердил выполнение."
        return {"ok": True, "message": message[:500]}
    content = None if action["method"] == "GET" or action["body"] is None else json.dumps(
        action["body"], ensure_ascii=False).encode("utf-8")
    request = Request(checked_url(action["url"]), data=content, method=action["method"],
                      headers={"Content-Type": "application/json"} if content is not None else {})
    with OPENER.open(request, timeout=8) as response:
        return {"ok": True, "message": f"API вернул HTTP {response.status}."}


class Handler(BaseHTTPRequestHandler):
    timeout = 15

    def respond(self, status, data):
        body = json.dumps(data, ensure_ascii=False).encode("utf-8")
        self.send_response(status)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Cache-Control", "no-store")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def dashboard_allowed(self):
        local_hosts = {f"localhost:{self.server.server_port}", f"127.0.0.1:{self.server.server_port}"}
        return (getattr(self.server, "secure_dashboard", False)
                or (self.client_address[0] == "127.0.0.1" and self.headers.get("Host") in local_hosts))

    def dashboard_role(self):
        if not self.dashboard_allowed():
            return None
        header = self.headers.get("Authorization", "")
        if header.startswith("Basic "):
            try:
                raw = base64.b64decode(header[6:], validate=True)
            except (ValueError, binascii.Error):
                return None
            identity, _, password = raw.partition(b":")
            accounts = read_config().get("accounts", {})
            for role in ("admin", "operator"):
                entry = accounts.get(role)
                if entry:
                    if (hmac.compare_digest(identity, entry["login"].encode())
                            and hmac.compare_digest(password_digest(password, bytes.fromhex(entry["salt"])),
                                                    entry["digest"])):
                        return role
                    continue
                credential = self.server.dashboard_credentials.get(role)
                if credential and hmac.compare_digest(raw, credential):
                    return role
        return None

    def send_dashboard_file(self, name):
        files = {"/": ("index.html", "text/html"), "/dashboard.js": ("dashboard.js", "text/javascript"),
                 "/audio-worklet.js": ("audio-worklet.js", "text/javascript")}
        path, mime = files[name]
        data = (DASHBOARD / path).read_bytes()
        self.send_response(200)
        self.send_header("Content-Type", mime + "; charset=utf-8")
        self.send_header("Content-Length", str(len(data)))
        self.send_header("Cache-Control", "no-store")
        self.send_header("X-Frame-Options", "DENY")
        self.end_headers()
        self.wfile.write(data)

    def route(self):
        key = self.headers.get("X-Board-Key", "").encode()
        self.role = "board" if hmac.compare_digest(key, self.server.board_key) else self.dashboard_role()
        if self.role is None:
            if not self.dashboard_allowed():
                self.respond(401, {"ok": False, "message": "Откройте веб-панель по HTTPS или на localhost."})
                return
            self.send_response(401)
            self.send_header("WWW-Authenticate", 'Basic realm="SmartBoard"')
            self.send_header("Content-Length", "0")
            self.end_headers()
            return
        if self.role != "board" and self.command == "POST" and self.headers.get("X-SmartBoard") != "1":
            self.respond(403, {"ok": False, "message": "Откройте веб-панель."})
            return
        if self.role == "operator" and (self.path in ("/config", "/oauth", "/settings", "/accounts")):
            self.respond(403, {"ok": False, "message": "Для настроек требуется администратор."})
            return
        try:
            self.handle_request()
        except StorageError as exc:
            self.respond(503, {"ok": False, "message": str(exc)})
        except HTTPError as exc:
            self.respond(502, {"ok": False, "message": f"Внешний сервис вернул HTTP {exc.code}."})
        except URLError:
            self.respond(502, {"ok": False, "message": "Внешний сервис недоступен."})
        except (ValueError, KeyError) as exc:
            self.respond(400, {"ok": False, "message": str(exc)})
        except ImportError as exc:
            module = exc.name or "не определён"
            self.log_error("Cannot import module: %s", module)
            self.respond(503, {"ok": False, "message": f"Мост не загрузил модуль {module}. "
                         "Установите requirements.txt в окружении Python, которым запущен мост."})
        except Exception as exc:
            # Avoid logging request bodies, secrets or upstream URLs.
            self.log_error("Operation failed: %s", type(exc).__name__)
            self.respond(500, {"ok": False, "message": "Ошибка локального сервиса. Проверьте модели и журнал."})

    def handle_request(self):
        if self.command == "GET" and self.path in ("/", "/dashboard.js", "/audio-worklet.js") and self.role != "board":
            self.send_dashboard_file(self.path)
            return
        if self.command == "GET" and self.path == "/profile" and self.role != "board":
            settings = read_config()
            self.respond(200, {"role": self.role, "assistant_name": settings["assistant_name"],
                               "voice_mode": settings["voice_mode"],
                               "speaker_mode": settings["speaker_mode"],
                               "storage": "esp8266" if BOARD_STORAGE is not None else "computer"})
            return
        if self.path == "/voice-stream":
            if self.role == "board" or self.command != "POST":
                raise ValueError("Для микрофона откройте защищённую веб-панель.")
            session = self.headers.get("X-Voice-Session", "")
            size = int(self.headers.get("Content-Length", 0))
            if not re.fullmatch(r"[a-f0-9-]{36}", session) or not 0 < size <= MAX_PCM or size % 2:
                raise ValueError("Неверные данные микрофона.")
            pcm = self.rfile.read(size)
            if len(pcm) != size:
                raise ValueError("Неполные данные микрофона.")
            settings = read_config()

            def immediate(text):
                index, _ = literal_match(text, settings["actions"])
                return index is not None and settings["actions"][index].get("immediate", False)

            command, message = microphone_command(session, pcm, settings,
                                                  self.headers.get("X-Voice-Final") == "1", immediate)
            if command is None:
                self.respond(200, {"executed": False, "message": message})
            else:
                self.run_text(command, settings, confirmed=True)
            return
        if self.command == "GET" and self.path == "/playback":
            self.respond(200, PLAYER.status())
            return
        settings = read_config()
        if self.command == "GET" and self.path == "/config":
            self.respond(200, public_settings(settings, admin=self.role == "admin"))
            return
        if self.command != "POST" or self.path not in ("/config", "/oauth", "/run", "/voice", "/tone", "/stop", "/settings", "/accounts", "/preferences"):
            self.respond(404, {"ok": False, "message": "Нет такого метода."})
            return
        size = int(self.headers.get("Content-Length", 0))
        if not 0 < size <= (MAX_PCM if self.path == "/voice" else MAX_JSON):
            raise ValueError("Некорректный размер запроса.")
        raw = self.rfile.read(size)
        if len(raw) != size:
            raise ValueError("Неполный запрос.")
        if self.path == "/voice":
            if len(raw) % 2:
                raise ValueError("Получен неполный сэмпл PCM.")
            self.run_text(transcribe(raw), settings, voice=True)
            return
        if BOARD_STORAGE is not None and self.role == "board" and self.path in ("/config", "/oauth", "/preferences"):
            self.respond(409, {"ok": False, "message": "Сохраните настройки в новой панели на компьютере с мостом."})
            return
        data = json.loads(raw)
        if not isinstance(data, dict):
            raise ValueError("Ожидается JSON-объект.")
        if self.path == "/preferences":
            if not data or data.keys() - {"voice_mode", "speaker_mode"}:
                raise ValueError("Неизвестная настройка микрофона.")
            if "voice_mode" in data and data["voice_mode"] not in ("click", "hold", "always"):
                raise ValueError("Неизвестный режим микрофона.")
            if "speaker_mode" in data:
                if self.role != "admin":
                    self.respond(403, {"ok": False, "message": "Для проверки говорящего требуется администратор."})
                    return
                if data["speaker_mode"] not in ("verified", "one_speaker"):
                    raise ValueError("Неизвестный режим проверки голоса.")
            with CONFIG_LOCK:
                updated = read_config() | data
                save_config(updated)
            self.respond(200, {"ok": True, "voice_mode": updated["voice_mode"], "speaker_mode": updated["speaker_mode"]})
        elif self.path == "/accounts":
            if self.role != "admin":
                self.respond(403, {"ok": False, "message": "Для настроек требуется администратор."})
                return
            with CONFIG_LOCK:
                save_config(update_accounts(read_config(), data))
            self.respond(200, {"ok": True, "message": "Учётные данные сохранены. При запросе войдите снова."})
        elif self.path == "/settings":
            if self.role != "admin":
                self.respond(403, {"ok": False, "message": "Для настроек требуется администратор."})
                return
            with CONFIG_LOCK:
                current = read_config()
                environment = current.get("environment", {}).copy()
                for name, value in data.items():
                    if (name not in (*PUBLIC_ENV, *PRIVATE_ENV) or os.environ.get(name)
                            or not isinstance(value, str) or len(value) > 2048
                            or any(char in value for char in "\r\n\0")):
                        raise ValueError("Неверное или недоступное для изменения значение.")
                    environment[name] = value.strip()
                save_config(current | {"environment": environment})
            encoder.cache_clear()
            phrase_vectors.cache_clear()
            speech_model.cache_clear()
            self.respond(200, public_settings(read_config(), admin=True))
        elif self.path == "/tone":
            self.respond(200, PLAYER.tone())
        elif self.path == "/stop":
            self.respond(200, execute({"kind": "stop"}, settings))
        elif self.path == "/config":
            with CONFIG_LOCK:
                updated = new_settings(data, read_config())
                save_config(updated)
            self.respond(200, public_settings(updated, admin=self.role == "admin"))
        elif self.path == "/oauth":
            exchange_code(settings, data.get("code"))
            self.respond(200, {"ok": True, "message": "Токен сохранён. Доступ к Музыке проверяется поиском."})
        else:
            text = data.get("text")
            if not isinstance(text, str) or len(text) > 300:
                raise ValueError("Введите команду длиной до 300 символов.")
            self.run_text(text, settings, voice=self.role != "board")

    def run_text(self, text, settings, voice=False, confirmed=False):
        text = " ".join(text.split())
        if self.role in ("admin", "operator"):
            remember_command(text)
        command = text if confirmed else after_wake(text, settings["assistant_name"])
        if command is None and voice and text:
            self.respond(200, {"ok": False, "message": f"Начните команду с имени «{settings['assistant_name']}»."})
            return
        command = text if command is None else command
        details = {"text": text, "threshold": settings["threshold"], "executed": confirmed}
        if not command:
            self.respond(200, details | {"ok": False, "message": "Команда не распознана."})
            return
        index, score, argument = command_match(command, settings["actions"], match)
        details["score"] = round(score, 1)
        if index is None or score < settings["threshold"]:
            self.respond(200, details | {"ok": False, "message": "Однозначная команда не найдена."})
            return
        action = settings["actions"][index]
        self.respond(200, details | {"action": action["name"]} | execute(action, settings, argument))

    do_GET = route
    do_POST = route


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--bind", default="0.0.0.0")
    parser.add_argument("--port", type=int, default=8787)
    parser.add_argument("--board-serial", default=os.environ.get("SMARTBOARD_SERIAL_PORT"))
    parser.add_argument("--initialize-board-storage", action="store_true",
                        help="инициализировать LittleFS, если файловая система не монтируется")
    parser.add_argument("--tls-cert")
    parser.add_argument("--tls-key")
    parser.add_argument("--tls-port", type=int, default=8443)
    operation = parser.add_mutually_exclusive_group()
    operation.add_argument("--check-yandex", choices=("home", "music"), help="проверить API без запуска моста")
    operation.add_argument("--authorize-yandex-music", action="store_true", help="подтвердить вход на странице Яндекс OAuth")
    args = parser.parse_args()
    key = os.environ.get("SMARTBOARD_KEY", "").encode()
    if args.initialize_board_storage and not args.board_serial:
        parser.error("--initialize-board-storage requires --board-serial")
    if args.board_serial:
        if len(key) < 20:
            parser.error("SMARTBOARD_KEY must be at least 20 bytes")
        try:
            connect_board_storage(args.board_serial, key, args.initialize_board_storage)
            print("Настройки загружены из флеш-памяти ESP8266.", flush=True)
        except StorageError as exc:
            parser.exit(1, f"{exc}\n")
    if args.check_yandex or args.authorize_yandex_music:
        try:
            if args.check_yandex == "home":
                result = home_request("GET", HOME_INFO)
                devices = [{"name": item["name"], "id": item["id"]} for item in result["devices"]]
                print(json.dumps({"devices": devices}, ensure_ascii=False, indent=2))
            else:
                token = authorize_music() if args.authorize_yandex_music else music_token(read_config())
                check_music(token)
        except KeyboardInterrupt:
            parser.exit(130, "Авторизация отменена.\n")
        except ValueError as exc:
            parser.exit(1, f"{exc}\n")
        except HTTPError as exc:
            parser.exit(1, f"API вернул HTTP {exc.code}.\n")
        except ImportError:
            parser.exit(1, "Установите библиотеку yandex-music в окружение моста.\n")
        except Exception as exc:
            parser.exit(1, f"Запрос отклонён или сервис недоступен ({type(exc).__name__}).\n")
        return
    if len(key) < 20:
        parser.error("SMARTBOARD_KEY must be at least 20 bytes")
    if os.name == "posix":
        os.umask(0o077)
    admin = os.environ.get("SMARTBOARD_ADMIN_PASSWORD", "")
    operator = os.environ.get("SMARTBOARD_OPERATOR_PASSWORD", "")
    credentials = {"admin": ("admin:" + admin).encode()} if len(admin) >= 12 else {}
    if len(operator) >= 12 and operator != admin:
        credentials["operator"] = ("operator:" + operator).encode()

    def listener(port):
        value = ThreadingHTTPServer((args.bind, port), Handler)
        value.board_key = key
        value.dashboard_credentials = credentials
        return value

    if bool(args.tls_cert) != bool(args.tls_key):
        parser.error("--tls-cert and --tls-key are required together")
    server = listener(args.port)
    tls = None
    if args.tls_cert:
        context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        context.load_cert_chain(args.tls_cert, args.tls_key)
        tls = listener(args.tls_port)
        tls.secure_dashboard = True
        tls.socket = context.wrap_socket(tls.socket, server_side=True)
        threading.Thread(target=tls.serve_forever, daemon=True).start()
    print(f"SmartBoard listening on {args.bind}:{args.port}", flush=True)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        if tls:
            tls.shutdown()
            tls.server_close()
        server.server_close()
        PLAYER.stop()
        if BOARD_STORAGE is not None:
            BOARD_STORAGE.close()


if __name__ == "__main__":
    main()
