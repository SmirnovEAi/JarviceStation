"""Local voice and API service for SmartBoard."""
import argparse
import base64
import binascii
import ssl
import hmac
import json
import os
import re
import threading
from functools import lru_cache
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.error import HTTPError, URLError
from urllib.parse import quote, urlencode, urlsplit
from urllib.request import Request

from api.yandex_home import HOME_INFO, home_request, home_route
from api.yandex_music import check_music, music_source, music_token, search_music
from api.models import agent_reply
from api.chatgpt import ChatGPT
from services.vault import Vault
from routers import oauth
from routers.commands import dispatch
from schemas.command import MAX_BODY
from services.accounts import password_digest, update_accounts
from services.semantic import DEFAULT_MODEL, ModelUnavailable, SemanticSearch
from services.speech import SpeechOutput
from schemas.settings import new_settings
from utils.config import setting_value, PUBLIC_ENV, PRIVATE_ENV
from utils.http import OPENER
from commands import literal_match
from player import AudioPlayer
from board_storage import BoardStorage, StorageError
from speech_session import microphone_command

CONFIG = Path(__file__).with_name("settings.json")
MAX_JSON = MAX_BODY
MAX_PCM = 1_920_000
DASHBOARD = Path(__file__).with_name('dashboard')
MUSIC_LOCK = threading.Lock()
MUSIC_QUEUE = []
CONFIG_LOCK = threading.RLock()
SEMANTIC = SemanticSearch()
BOARD_STORAGE = None
CHAT = None
BOARD_CONFIG = None
PLAYER = AudioPlayer()
SPEECH = SpeechOutput()
MEDIA = Path(__file__).with_name("media")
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
        {"name": "Спросить Claude", "kind": "claude", "section": "claude",
         "phrases": ["спроси клода", "спроси claude"], "mode": "append", "match": "prefix"},
    ],
    "client_id": "", "client_secret": "", "access_token": "",
}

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
        if action["kind"] == "openai":
            continue  # GPT is a reserved route, never an approximate match.
        if (action["kind"] == "music" and "mode" not in action
                and action.get("query") == "Кино Группа крови"
                and action["phrases"] == ["найди песню кино группа крови"]):
            action = DEFAULT["actions"][2] | {"play": action.get("play", True)}
        actions.append(action)
    for action in DEFAULT["actions"]:
        if action["kind"] not in ("music_next", "stop", "claude"):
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
            raise StorageError("Не удалось подготовить LittleFS на ESP.")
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
        "storage": "usb" if BOARD_STORAGE is not None else "computer",
        "has_secret": bool(settings["client_secret"]), "has_token": bool(music_token(settings))
    } | ({
        "chatgpt": {"enabled": CHAT is not None, "connected": bool(CHAT and CHAT.connected())},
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
    if origin(url)[1].rstrip(".").lower() in {"api.openai.com", "auth.openai.com"}:
        raise ValueError("Используйте ДжарвисGPT.")
    if origin(url) not in {origin(item) for item in allowed}:
        raise ValueError("Добавьте адрес API в SMARTBOARD_API_ORIGINS на компьютере.")
    return url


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


def configure_search(settings):
    global SEMANTIC
    local = CONFIG.parent.parent / ".jarvice" / "e5"
    default = str(local) if (local / "model.safetensors").is_file() else DEFAULT_MODEL
    source = setting_value(settings, "SMARTBOARD_E5_MODEL", default)
    if source != SEMANTIC.source:
        SEMANTIC = SemanticSearch(source)
    # A fresh install should not download hundreds of MB for exact-only use.
    if os.path.isdir(source):
        SEMANTIC.start()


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
    if kind == "claude":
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
        result = home_request(settings, action["method"], action["url"], action["body"])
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

    def log_request(self, code="-", size="-"):
        # OAuth callback URLs carry single-use credentials.
        self.log_message("%s %s", self.command, code)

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
        except ModelUnavailable as exc:
            self.respond(503, {"ok": False, "executed": False, "semantic_state": exc.state, "message": str(exc)})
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

    def suppress_echo(self):
        if not SPEECH.status()["speaking"]:
            return False
        self.respond(200, {"ok": False, "executed": False, "speaking": True,
                           "message": "ДжарвисGPT озвучивает ответ."})
        return True

    def handle_request(self):
        if oauth.handle(self, CHAT):
            return
        if self.command == "GET" and self.path in ("/", "/dashboard.js", "/audio-worklet.js") and self.role != "board":
            self.send_dashboard_file(self.path)
            return
        if self.command == "GET" and self.path == "/profile" and self.role != "board":
            settings = read_config()
            self.respond(200, {"role": self.role, "assistant_name": settings["assistant_name"],
                               "semantic_state": SEMANTIC.state,
                               "voice_mode": settings["voice_mode"],
                               "speaker_mode": settings["speaker_mode"],
                               "storage": "usb" if BOARD_STORAGE is not None else "computer"})
            return
        if self.command == "GET" and self.path == "/speech":
            self.respond(200, SPEECH.status())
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
            if self.suppress_echo():
                return
            settings = read_config()

            def immediate(text):
                index, _ = literal_match(text, settings["actions"])
                return index is not None and settings["actions"][index].get("immediate", False)

            command, message = microphone_command((self.role, session), pcm, settings,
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
        if self.command != "POST" or self.path not in ("/config", "/oauth", "/run", "/voice", "/tone", "/stop", "/speech/stop", "/settings", "/accounts", "/preferences"):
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
            if self.suppress_echo():
                return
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
                updated = current | {"environment": environment}
                save_config(updated)
                configure_search(updated)
            speech_model.cache_clear()
            self.respond(200, public_settings(read_config(), admin=True) | {"semantic_state": SEMANTIC.state})
        elif self.path == "/tone":
            self.respond(200, PLAYER.tone())
        elif self.path == "/stop":
            SPEECH.stop()
            self.respond(200, execute({"kind": "stop"}, settings))
        elif self.path == "/speech/stop":
            SPEECH.stop()
            self.respond(200, {"ok": True, "message": "Озвучка остановлена."})
        elif self.path == "/config":
            with CONFIG_LOCK:
                updated = new_settings(data, read_config(), media_file=media_file, checked_url=checked_url)
                save_config(updated)
            self.respond(200, public_settings(updated, admin=self.role == "admin"))
        elif self.path == "/oauth":
            exchange_code(settings, data.get("code"))
            self.respond(200, {"ok": True, "message": "Токен сохранён. Доступ к Музыке проверяется поиском."})
        else:
            self.run_text(data.get("text"), settings, voice=self.role != "board")

    def run_text(self, text, settings, voice=False, confirmed=False):
        result = dispatch(text, settings, self.role, match=SEMANTIC.match, execute=execute, speak=SPEECH.speak,
                          remember=remember_command, chat=CHAT, board=BOARD_STORAGE, bare=not voice and self.role == "board")
        self.respond(200, result | {"executed": confirmed})

    do_GET = route
    do_POST = route


def main():
    global CHAT
    parser = argparse.ArgumentParser()
    parser.add_argument("--bind", default="0.0.0.0")
    parser.add_argument("--port", type=int, default=8787)
    parser.add_argument("--board-serial", default=os.environ.get("SMARTBOARD_SERIAL_PORT"))
    parser.add_argument("--initialize-board-storage", action="store_true",
                        help="инициализировать LittleFS, если файловая система не монтируется")
    parser.add_argument("--chatgpt-board", action="store_true")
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
    if args.chatgpt_board and not args.board_serial:
        parser.error("--chatgpt-board requires --board-serial")
    if args.board_serial:
        if len(key) < 20:
            parser.error("SMARTBOARD_KEY must be at least 20 bytes")
        try:
            connect_board_storage(args.board_serial, key, args.initialize_board_storage)
            if args.chatgpt_board:
                CHAT = ChatGPT(Vault(BOARD_STORAGE))
            print("Настройки загружены из флеш-памяти ESP.", flush=True)
        except StorageError as exc:
            parser.exit(1, f"{exc}\n")
    if args.check_yandex or args.authorize_yandex_music:
        try:
            if args.check_yandex == "home":
                result = home_request(read_config(), "GET", HOME_INFO)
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
    configure_search(read_config())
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
        SPEECH.stop()
        PLAYER.stop()
        if BOARD_STORAGE is not None:
            BOARD_STORAGE.close()


if __name__ == "__main__":
    main()
