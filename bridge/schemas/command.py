"""Parse the wake phrase once, before semantic matching. Never normalise a prompt."""

from dataclasses import dataclass
import re

MAX_TEXT = 4096
MAX_BODY = 24 * 1024
BASE = r"(?:джарвис|jarvis)"
SEPARATOR = r"[\s,.\-—:]*"
SPECIAL = re.compile(
    rf"^\s*{BASE}{SEPARATOR}(?:(?P<gpt>gpt|гпт|джи\s*пи\s*ти)|(?P<code>code|код|коуд))(?=$|[^\w])",
    re.I,
)


@dataclass(frozen=True)
class Command:
    route: str
    tail: str
    wake: str = ""


def parse(text, name="Джарвис", *, bare=False):
    if not isinstance(text, str) or not text.strip() or len(text) > MAX_TEXT or "\0" in text:
        raise ValueError(f"Введите команду до {MAX_TEXT} символов.")
    match = SPECIAL.match(text)
    if match:
        route = match.lastgroup
    else:
        match = re.match(rf"^\s*(?:{BASE}|{re.escape(name)})(?=$|[^\w])", text, re.I)
        route = "general"
    if not match:
        return Command("general", text) if bare else None
    tail = re.sub(r"^[,:;—]?\s*", "", text[match.end() :], count=1)
    return Command(route, tail, match.group().strip())
