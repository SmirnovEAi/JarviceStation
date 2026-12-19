"""Reserved destinations never enter the configurable semantic matcher."""

import os
import re
from api import media, remote, tv
from api.models import agent_reply
from commands import command_match
from schemas.command import parse, Command
from utils.config import setting_value

PC_COMMANDS = {
    "статус пк": "status",
    "результат кода": "result",
    "заблокируй пк": "lock",
    "включи пк": "wake",
}
MUSIC = re.compile(
    r"(?:(включи|найди)\s+)?(spotify|спотифай|youtube music|ютуб мьюзик|ютуб музыка)(?:\s+(.+))?", re.I | re.S
)
TV = re.compile(r"(яндекс|сбер)\s*(?:тв|телевизор|ти ви)\s+(.+)")
TV_FIRST = re.compile(r"(включи|выключи|громче|тише)\s+(яндекс|сбер)\s*(?:тв|телевизор|ти ви)")


def require_pc(role):
    if role != "admin" and not (role == "board" and os.environ.get("PC_ALLOW_BOARD") == "1"):
        raise ValueError("Команды ПК разрешены администратору и явно подключённой плате.")


def builtin(text, settings, role, board):
    normalized = " ".join(text.casefold().split()).strip(".,!? ")
    normalized = re.sub(r"\b(?:пэ ка|компьютер)$", "пк", normalized)
    if normalized in PC_COMMANDS:
        require_pc(role)
        action = PC_COMMANDS[normalized]
        if action == "wake" and os.environ.get("PC_WAKE") == "usb":
            if board is None or board.request(b"WAKE") != b"OK":
                raise ValueError("ESP32 не подтвердила отправку Wake-on-LAN по USB.")
            return {"ok": True, "message": "ESP32 отправила пакет пробуждения. Проверьте статус ПК."}
        return remote.wake() if action == "wake" else remote.pc(action)
    direct = TV_FIRST.fullmatch(normalized)
    if direct:
        return tv.control(settings, direct[2], direct[1])
    match = TV.fullmatch(normalized)
    if match:
        vendor, operation = match.groups()
        if operation not in tv.OPERATIONS:
            raise ValueError("Команда ТВ неизвестна. Попробуйте «громче» или «выключи».")
        return tv.control(settings, vendor, operation)
    match = MUSIC.fullmatch(text.strip())
    if match:
        verb, provider, query = match.groups()
        if not query or not query.strip():
            raise ValueError("После названия сервиса укажите трек.")
        if provider.casefold() in ("spotify", "спотифай"):
            return media.spotify(settings, query, (verb or "").casefold() == "включи")
        return media.youtube(settings, query)
    return None


def dispatch(text, settings, role, *, match, execute, chat=None, board=None, remember=None, bare=False, speak=None):
    parsed = text if isinstance(text, Command) else parse(text, settings["assistant_name"], bare=bare)
    if not parsed:
        return {"ok": False, "message": "Начните с «Джарвис», «ДжарвисGPT» или «ДжарвисCode»."}
    tail = parsed.tail
    if not tail.strip():
        return {"ok": False, "message": "После обращения нужна команда."}
    if parsed.route == "gpt":
        if chat is not None:
            result = chat.reply(tail, setting_value(settings, "OPENAI_MODEL"))
        else:
            result = agent_reply("openai", tail, settings)
        if speak and result.get("ok") and result.get("message"):
            result = result | speak(result["message"])
        return result | {"action": "ДжарвисGPT"}
    if parsed.route == "code":
        require_pc(role)
        return remote.pc("code", tail) | {"action": "ДжарвисCode"}
    result = builtin(tail, settings, role, board)
    if result is not None:
        return result
    actions = [item for item in settings["actions"] if item["kind"] not in ("openai", "code", "codex")]
    index, score, argument = command_match(tail, actions, match)
    details = {"text": tail, "threshold": settings["threshold"], "score": round(score, 1)}
    if index is None or score < settings["threshold"]:
        return details | {"ok": False, "message": "Однозначная команда не найдена."}
    if remember and role in ("admin", "operator") and len(tail) <= 300:
        remember(tail)
    action = actions[index]
    return details | {"action": action["name"]} | execute(action, settings, argument)
