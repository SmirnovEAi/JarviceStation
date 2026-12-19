"""Opt-in test of the local USB panel while the C3 has no home Wi-Fi."""
import base64
import http.client
import json
from pathlib import Path
import sys
import time

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "ESP32Station"))
from usb_panel import secret


def run():
    host = "127.0.0.1:8787"
    headers = {"Authorization": "Basic " + base64.b64encode(b"admin:" + secret("ADMIN_PASSWORD")).decode(),
               "X-SmartBoard": "1", "Content-Type": "application/json", "Origin": "http://" + host}

    def request(op):
        connection = http.client.HTTPConnection(host, timeout=12)
        try:
            connection.request("POST", "/station", json.dumps({"op": op}), headers)
            response = connection.getresponse()
            if response.status != 200:
                raise RuntimeError(f"USB panel HTTP {response.status}")
            data = json.loads(response.read())
            if not data.get("ok") or data.get("board") != "ESP32-C3":
                raise RuntimeError("No confirmation from C3")
            return data
        finally:
            connection.close()

    status = request("status")
    if (not status["ap"] or status["ip"] or status["busy"] or status["scanning"]
            or status["connecting"] or status["bleState"] != "off"):
        raise RuntimeError("Requires an idle, offline station with setup AP enabled")
    status = request("scan")
    deadline = time.monotonic() + 23
    while status["scanning"] and time.monotonic() < deadline:
        time.sleep(.7)
        status = request("status")
    if status["scanning"] or not status["networks"]:
        raise RuntimeError("Scan incomplete or no 2.4 GHz network in range")
    print("Networks found:", len(status["networks"]), flush=True)
    # Close the browser first so the local HTTP server can release its serial port.
    time.sleep(18)
    after = request("status")
    if not after["ap"] or status["networks"] != after["networks"]:
        raise RuntimeError("AP or network list lost after idle interval")
    print("USB scan and state after idle OK")


if __name__ == "__main__":
    run()
