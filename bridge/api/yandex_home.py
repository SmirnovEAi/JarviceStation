import json
import re
from urllib.request import Request
from urllib.error import HTTPError
from utils.config import setting_value
from utils.http import OPENER

HOME_API = "https://api.iot.yandex.net"
HOME_INFO = HOME_API + "/v1.0/user/info"
HOME_ACTIONS = HOME_API + "/v1.0/devices/actions"
HOME_DEVICE = re.compile(re.escape(HOME_API) + r"/v1\.0/devices/[A-Za-z0-9_-]{1,128}")


def home_route(method, url):
    return (method == "GET" and (url == HOME_INFO or HOME_DEVICE.fullmatch(url) is not None)) or (
        method == "POST" and url == HOME_ACTIONS
    )


def home_capabilities(devices, field):
    return {
        (device["id"], capability["type"], capability["state"]["instance"]): capability["state"]
        for device in devices
        for capability in device[field]
    }


def home_request(settings, method, url, body=None):
    if not home_route(method, url):
        raise ValueError("Неподдерживаемый запрос к Дому с Алисой.")
    token = setting_value(settings, "SMARTBOARD_YANDEX_HOME_TOKEN").strip()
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
            raise ValueError(
                f"Дом с Алисой отклонил токен (HTTP {exc.code}). Проверьте право {scope}."
            ) from None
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
