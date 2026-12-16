"""TV actions are limited to capabilities exposed by the paired device."""

import os
import re
from urllib.parse import urlsplit

from api.yandex_home import HOME_ACTIONS, HOME_API, home_request
from utils.config import setting_value
from utils.http import json_call

OPERATIONS = {
    "включи": ("turn_on", "on_off", "on", True),
    "выключи": ("turn_off", "on_off", "on", False),
    "громче": ("volume_up", "range", "volume", 1),
    "тише": ("volume_down", "range", "volume", -1),
    "без звука": ("volume_mute", "toggle", "mute", True),
    "верни звук": ("volume_mute", "toggle", "mute", False),
}


def control(settings, vendor, operation):
    service, capability, instance, value = OPERATIONS[operation]
    if vendor == "яндекс":
        device = setting_value(settings, "YANDEX_TV_ID")
        if not re.fullmatch(r"[A-Za-z0-9_-]{1,128}", device):
            raise ValueError("Укажите ID телевизора в Яндекс Доме.")
        kind = "devices.capabilities." + capability
        info = home_request(settings, "GET", HOME_API + "/v1.0/devices/" + device)
        if not any(
            item["type"] == kind
            and (item.get("parameters") or {}).get(
                "instance", (item.get("state") or {}).get("instance", "on")
            )
            == instance
            for item in info.get("capabilities", [])
        ):
            raise ValueError("Телевизор не сообщает о поддержке этой команды.")
        state = {"instance": instance, "value": value}
        if capability == "range":
            state["relative"] = True
        action = {"type": kind, "state": state}
        home_request(settings, "POST", HOME_ACTIONS, {"devices": [{"id": device, "actions": [action]}]})
        return {"ok": True, "message": "Яндекс Дом подтвердил команду ТВ."}
    entity = setting_value(settings, "SBER_TV_ENTITY")
    token = setting_value(settings, "HA_TOKEN")
    origin = os.environ.get("HA_URL", "").rstrip("/")
    url = urlsplit(origin)
    if (
        url.scheme != "https"
        or not url.hostname
        or url.username
        or url.path
        or url.query
        or url.fragment
        or not token
        or not re.fullmatch(r"media_player\.[a-z0-9_]+", entity)
    ):
        raise ValueError("Настройте HTTPS Home Assistant, токен и сущность Сбер ТВ.")
    body = {"entity_id": entity}
    if service == "volume_mute":
        body["is_volume_muted"] = value
    headers = {"Authorization": "Bearer " + token}
    current = json_call(origin + "/api/states/" + entity, headers=headers)
    if current.get("state") in (None, "unavailable", "unknown"):
        raise ValueError("Сбер ТВ недоступен в Home Assistant.")
    json_call(origin + "/api/services/media_player/" + service, method="POST", headers=headers, data=body)
    return {"ok": True, "message": "Home Assistant принял команду для Сбер ТВ."}
