"""One operator-selected target. No arbitrary commands, hosts or network broadcasts."""

import json
import os
import ipaddress
import re
import secrets
import socket
import time
from urllib.parse import urlsplit
from services.pc import PATH, signature
from utils.http import json_call


def pc(action, prompt=""):
    base = os.environ.get("PC_URL", "").rstrip("/")
    parsed = urlsplit(base)
    key = os.environ.get("PC_KEY", "").encode()
    if (
        len(key) < 32
        or not parsed.hostname
        or parsed.username is not None
        or parsed.path
        or parsed.query
        or parsed.fragment
        or not (parsed.scheme == "https" or (parsed.scheme == "http" and parsed.hostname == "127.0.0.1"))
    ):
        raise ValueError("Настройте PC_KEY и адрес ПК по HTTPS через VPN или на loopback.")
    body = json.dumps({"action": action, "prompt": prompt}, ensure_ascii=False).encode()
    stamp, nonce = str(int(time.time())), secrets.token_hex(16)
    headers = {
        "Content-Type": "application/json",
        "X-Time": stamp,
        "X-Nonce": nonce,
        "X-Mac": signature(key, stamp, nonce, body),
    }
    result = json_call(base + PATH, method="POST", headers=headers, data=body)
    return {"ok": result["ok"] is True, "message": str(result["message"])[:4000]}


def wake():
    mac = os.environ.get("WOL_MAC", "")
    if not re.fullmatch(r"(?:[a-fA-F0-9]{2}:){5}[a-fA-F0-9]{2}", mac):
        raise ValueError("Настройте WOL_MAC сетевой карты ПК.")
    address = ipaddress.IPv4Interface(os.environ.get("WOL_INTERFACE", "0.0.0.0/32"))
    if not address.ip.is_private or address.network.prefixlen not in range(16, 31):
        raise ValueError("Укажите локальный IPv4 и маску WOL_INTERFACE на мосту.")
    packet = b"\xff" * 6 + bytes.fromhex(mac.replace(":", "")) * 16
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
        sock.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1)
        sock.bind((str(address.ip), 0))
        sock.sendto(packet, (str(address.network.broadcast_address), 9))
    return {"ok": True, "message": "Пакет Wake-on-LAN отправлен. Проверьте статус ПК."}
