"""Convert a single-peer WireGuard profile for the C3. Never log key material."""

import argparse
import base64
import configparser
import ipaddress
import os
from pathlib import Path
import re
import tempfile

DEST = Path(__file__).resolve().parents[1] / "ESP32C3AudioBridge" / "vpn.h"


def convert(source, bridge):
    cfg = configparser.ConfigParser(interpolation=None, inline_comment_prefixes=("#",))
    cfg.read_string(source)
    if set(cfg.sections()) != {"Interface", "Peer"} or cfg.defaults():
        raise ValueError
    interface, peer = cfg["Interface"], cfg["Peer"]
    if set(interface) - {"address", "privatekey"} or set(peer) - {"endpoint", "publickey", "allowedips"}:
        raise ValueError
    address = ipaddress.IPv4Interface(interface["Address"]).ip
    target = ipaddress.IPv4Address(bridge)
    for ip in (address, target):
        if not any(
            ip in ipaddress.ip_network(net) for net in ("10.0.0.0/8", "192.168.0.0/16", "172.16.0.0/12")
        ):
            raise ValueError
    if address == target or peer["AllowedIPs"].strip() != "0.0.0.0/0":
        raise ValueError
    private, public = interface["PrivateKey"], peer["PublicKey"]
    for key in (private, public):
        decoded = base64.b64decode(key, validate=True)
        if len(decoded) != 32 or not any(decoded) or len(key) != 44:
            raise ValueError
    host, port = peer["Endpoint"].rsplit(":", 1)
    if not re.fullmatch(r"[a-zA-Z0-9.-]{1,253}", host) or not 1 <= int(port) <= 65535:
        raise ValueError
    values = {"ADDRESS": address, "PRIVATE": private, "PUBLIC": public, "HOST": host, "BRIDGE_IP": target}
    return (
        "#pragma once\n"
        + "".join(f'constexpr char WG_{name}[] = "{value}";\n' for name, value in values.items())
        + f"constexpr uint16_t WG_PORT = {int(port)};\n"
    )


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("profile", type=Path)
    parser.add_argument("--bridge", required=True, help="WireGuard IPv4 of the bridge")
    args = parser.parse_args()
    try:
        data = convert(args.profile.read_text(), args.bridge)
    except (OSError, configparser.Error, ValueError, KeyError):
        parser.error(
            "Нужен профиль IPv4 с одним пиром, без PSK, DNS и дополнительных опций. См. tools/README.md."
        )
    with tempfile.NamedTemporaryFile(mode="w", dir=DEST.parent, suffix=".tmp", delete=False) as file:
        file.write(data)
    os.replace(file.name, DEST)
    print("Создан локальный vpn.h. Проверьте BRIDGE_URL и соберите профиль c3-vpn.")


if __name__ == "__main__":
    main()
