from commands import words
from schemas.command import parse
from api.yandex_home import home_route


def new_settings(data, current, *, media_file, checked_url):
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
        if (
            not isinstance(name, str)
            or not name.strip()
            or len(name) > 90
            or kind not in ("demo", "music", "music_next", "stop", "http", "file", "claude")
        ):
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
        previous = next(
            (item for item in current["actions"] if item["name"] == name.strip() and item["kind"] == kind), {}
        )
        mode = action.get("mode", previous.get("mode", "fixed"))
        matching = action.get("match", previous.get("match", "similarity"))
        section = action.get("section", previous.get("section", ""))
        if mode not in ("append", "fixed") or matching not in ("prefix", "similarity"):
            raise ValueError("Неверный режим команды.")
        if mode == "append" and kind not in ("music", "claude"):
            raise ValueError("Этот метод не принимает текстовое дополнение.")
        if section not in ("", "music", "tv", "lights", "climate", "routines", "openai", "claude", "bridge"):
            raise ValueError("Неизвестный раздел.")
        item.update(
            mode=mode,
            match=matching,
            section=section,
            immediate=mode == "fixed" and action.get("immediate", previous.get("immediate")) is True,
        )
        if kind == "music":
            query = action.get("query")
            if mode == "fixed":
                if not isinstance(query, str) or not query.strip() or len(query) > 160:
                    raise ValueError("Укажите запрос для фиксированной музыкальной команды.")
                item["query"] = query.strip()
            item["play"] = action.get("play") is True
        if kind == "claude" and mode == "fixed":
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
            item.update(
                method=method,
                url=url if home_route(method, url) else checked_url(url),
                body=action.get("body"),
            )
        clean.append(item)
    assistant_name = data.get("assistant_name", current["assistant_name"])
    if not isinstance(assistant_name, str) or not words(assistant_name) or len(assistant_name) > 40:
        raise ValueError("Укажите имя ассистента длиной до 40 символов.")
    reserved = parse(assistant_name.strip())
    if reserved and reserved.route != "general":
        raise ValueError("Обращения GPT и Code зарезервированы.")
    speaker_mode = data.get("speaker_mode", current["speaker_mode"])
    if speaker_mode not in ("verified", "one_speaker"):
        raise ValueError("Неизвестный режим проверки голоса.")
    updated = current | {
        "threshold": threshold,
        "actions": clean,
        "configured_actions": True,
        "assistant_name": assistant_name.strip(),
        "speaker_mode": speaker_mode,
    }
    for field in ("client_id", "client_secret", "access_token"):
        if field in data:
            value = data[field]
            if not isinstance(value, str) or len(value) > 2048 or any(c in value for c in "\r\n"):
                raise ValueError("Проверьте данные OAuth.")
            updated[field] = value.strip()
    return updated
