import json
from urllib.request import Request
from utils.config import setting_value
from utils.http import OPENER
from utils.egress import OPENAI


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
    transport = OPENAI if kind == "openai" else OPENER
    with transport.open(Request(url, json.dumps(data).encode(), headers=headers), timeout=30) as response:
        payload = json.load(response)
    if kind == "openai":
        parts = [
            part["text"]
            for item in payload.get("output", [])
            for part in item.get("content", [])
            if part.get("type") == "output_text"
        ]
    else:
        parts = [part["text"] for part in payload.get("content", []) if part.get("type") == "text"]
    return {"ok": bool(parts), "message": "\n".join(parts) or "Текстовый ответ не получен."}
