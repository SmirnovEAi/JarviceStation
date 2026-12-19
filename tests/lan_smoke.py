"""Opt-in physical C3 test. Emits a short tone on the current outputs."""
import argparse
import base64
import concurrent.futures
import http.client
import json
import os
from pathlib import Path
import secrets
import ssl
import time


def check(host, cert, password):
    context = ssl.create_default_context(cafile=str(cert))
    auth = base64.b64encode(("admin:" + password).encode()).decode()
    headers = {"Authorization": "Basic " + auth, "X-SmartBoard": "1", "Content-Type": "application/json"}

    class Receiver:
        def __init__(self):
            self.id = secrets.token_hex(5)
            self.data = bytearray()
            self.conn = http.client.HTTPSConnection(host, context=context, timeout=20)

        def post(self, op, **values):
            self.conn.request("POST", "/station", json.dumps(dict(op=op, **values)), headers)
            r = self.conn.getresponse()
            raw = r.read()
            if r.status != 200:
                raise RuntimeError("HTTP %d" % r.status)
            if not raw:
                raise RuntimeError("Empty response from C3")
            data = json.loads(raw)
            if not data.get("ok"):
                raise RuntimeError(data.get("message", "C3 error"))
            return data

        def exchange(self):
            d = self.post("node", id=self.id, name="Проверка", dev=[["abcd", "Тест", "o"]])
            self.data.extend(base64.b64decode(d.get("pcm", ""), validate=True))
            return "abcd" in d["use"]

        def enable(self, on):
            self.post("route", node=self.id, device="abcd", enable=on)

        def receive(self):
            stop = time.monotonic() + 13
            while len(self.data) < 16000 and time.monotonic() < stop:
                if not self.exchange():
                    raise RuntimeError("Route disappeared")
                time.sleep(.05)
            return len(self.data)

        def reset(self):
            for attempt in range(3):
                try:
                    if self.exchange():
                        self.enable(False)
                    return
                except (RuntimeError, OSError, http.client.HTTPException):
                    self.conn.close()
                    if attempt == 2:
                        raise

    clients = [Receiver(), Receiver()]
    first = clients[0]
    registered = []
    try:
        status = first.post("status")
        if status["busy"] or status["connecting"] or status["scanning"]:
            raise RuntimeError("Board busy")
        before = {n["id"]: n["played"] for n in first.post("peers")["nodes"]}
        for client in clients:
            client.exchange()
            registered.append(client)
        for client in clients:
            client.enable(True)
            if not client.exchange():
                raise RuntimeError("Route missing")
        first.post("run", text="Джарвис, проверка звука")
        with concurrent.futures.ThreadPoolExecutor(2) as pool:
            print("HTTPS bytes", list(pool.map(lambda client: client.receive(), clients)), flush=True)
        time.sleep(1.3)
        delta = [n["played"] - before[n["id"]] for n in first.post("peers")["nodes"]
                 if n["id"] in before and n["played"] > before[n["id"]]]
        print("Native playback bytes", delta, flush=True)
        if not (len(first.data) == 16000 and first.data == clients[1].data and any(first.data)):
            raise RuntimeError("Incomplete or different audio")
    finally:
        failed = []
        for client in registered:
            try:
                client.reset()
            except Exception:
                failed.append(client.id)
            finally:
                client.conn.close()
        if failed:
            raise RuntimeError("Remove test routes " + ", ".join(failed))
        print("Temporary routes cleared")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--tone", action="store_true", required=True)
    parser.add_argument("--host", default="jarvice.local")
    parser.add_argument("--cert", default=Path(".jarvice/jarvice.crt"), type=Path)
    args = parser.parse_args()
    check(args.host, args.cert, os.environ["SMARTBOARD_ADMIN_PASSWORD"])
