"""Optional localhost transport to the same C3 panel. No command dispatch or audio on PC."""
import argparse
import base64
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import hmac
import json
import os
import re
import signal
import threading
import time
from serial.tools.list_ports import comports
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parent
sys.path.insert(0, str(ROOT.parent / "bridge"))
from board_storage import BoardStorage, StorageError

PAGE = (ROOT / "src/page.h").read_bytes().split(b'R"page(', 1)[1].split(b')page"', 1)[0]


PIN = ROOT.parent / ".jarvice/usb-device"
USB_PAGE = PAGE.replace(b'<html lang="ru">', b'<html lang="ru" data-usb="1">', 1)
HOSTS = {"127.0.0.1:8787", "localhost:8787"}


def secret(name):
    value = os.getenv("SMARTBOARD_" + ("KEY" if name == "BOARD_KEY" else name))
    if value:
        return value.encode()
    src = (ROOT / "include/secrets.h").read_text()
    found = re.search(r'\b' + name + r'\[\]\s*=\s*("(?:\\.|[^"\\])*")', src)
    if not found:
        raise StorageError("Нет локальных параметров платы.")
    return json.loads(found[1]).encode()


def serial_id(item):
    return (item.serial_number or "").replace(":", "").lower()


def detect(expected):
    matches = [d for d in comports() if (d.vid, d.pid) == (0x303a, 0x1001)
               and serial_id(d) == expected and expected]
    if len(matches) != 1:
        raise StorageError("Подключите выбранную ESP32-C3 кабелем с передачей данных.")
    return matches[0].device


class UsbLink:
    """Reopen only the configured device. Never replay a command on replug."""
    def __init__(self, key, path=None, device=None):
        self.key, self.path, self.device = key, path, device
        self.board = None
        self.lock = threading.RLock()
        self.last = 0

    def close(self):
        with self.lock:
            if self.board:
                self.board.close()
                self.board = None

    def request(self, operation, payload, *, audio=False):
        with self.lock:
            try:
                path = detect(self.device) if self.device else self.path
                if self.board and self.board.port.port != path:
                    self.close()
                if not self.board:
                    self.board = BoardStorage(path, self.key)
                    if self.device and sys.platform == "darwin":
                        # macOS opens USB Serial/JTAG with both lines asserted.
                        # Deasserting them in sequence can reset a running C3.
                        self.board.port.dtr = self.board.port.rts = True
                if audio:
                    return self.board.request(operation, payload, station_audio=True)
                return self.board.request(operation, payload)
            except (StorageError, OSError):
                self.close()
                raise
            finally:
                self.last = time.monotonic()


class LocalPanel(ThreadingHTTPServer):
    def service_actions(self):
        if self.board.lock.acquire(blocking=False):
            try:
                if self.board.board and time.monotonic() - self.board.last > 15:
                    self.board.close()
            finally:
                self.board.lock.release()


def forward(board, body):
    record = board.request(b"STATION", base64.b64encode(body))
    if not record.startswith(b"DATA "):
        raise StorageError("Нет ответа от станции.")
    return base64.b64decode(record[5:], validate=True)


class Panel(BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def reply(self, status, body=b"", mime="application/json"):
        self.send_response(status)
        if status == 401:
            self.send_header("WWW-Authenticate", 'Basic realm="SmartBoard"')
        self.send_header("X-Frame-Options", "DENY")
        self.send_header("Cache-Control", "no-store")
        self.send_header("Content-Type", mime + "; charset=utf-8")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def route(self):
        host = self.headers.get("Host")
        if host not in getattr(self.server, "hosts", HOSTS):
            return self.reply(403)
        origin = getattr(self.server, "scheme", "http") + "://" + host
        if self.command == "POST" and self.headers.get("Origin", origin) != origin:
            return self.reply(403)
        if not hmac.compare_digest(self.headers.get("Authorization", "").encode(), self.server.auth):
            return self.reply(401)
        if self.command == "GET" and self.path == "/":
            return self.reply(200, USB_PAGE, "text/html")
        if self.command != "POST" or self.path != "/station":
            return self.reply(404)
        if self.headers.get("X-SmartBoard") != "1":
            return self.reply(403)
        try:
            size = int(self.headers.get("Content-Length", "0"))
            if not 0 < size <= 7200:
                return self.reply(413)
            self.connection.settimeout(8)
            body = self.rfile.read(size)
            if len(body) != size:
                return self.reply(400)
            data = forward(self.server.board, body)
        except (StorageError, ValueError, OSError):
            return self.reply(503, json.dumps({"message": "Нет ответа C3 по USB. Проверьте кабель и закройте монитор порта."}).encode())
        self.reply(200, data)

    do_GET = do_POST = route


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--port", help="Явно указанный USB-порт вместо привязки к серийному номеру")
    parser.add_argument("--bind-device", help="Запомнить порт выбранной C3 по серийному номеру")
    args = parser.parse_args()
    if args.bind_device:
        devices = [d for d in comports() if d.device == args.bind_device]
        if len(devices) != 1 or detect(serial_id(devices[0])) != args.bind_device:
            parser.error("Выберите одну ESP32-C3 с USB Serial/JTAG.")
        os.umask(0o077)
        PIN.parent.mkdir(exist_ok=True)
        PIN.write_text(serial_id(devices[0]) + "\n")
        sys.exit(0)
    try:
        key, password = secret("BOARD_KEY"), secret("ADMIN_PASSWORD")
        device = None if args.port else PIN.read_text().strip()
        if not args.port and not re.fullmatch("[a-f0-9]{12}", device):
            parser.error("Сначала выберите ESP32-C3 через --bind-device.")
    except (OSError, ValueError, StorageError):
        parser.error("Проверьте привязку USB и локальный include/secrets.h.")
    if len(key) < 20 or len(password) < 12 or any(v.startswith(b"REPLACE_WITH") for v in (key, password)):
        parser.error("Не заданы локальные параметры платы.")
    with LocalPanel(("127.0.0.1", 8787), Panel) as httpd:
        httpd.auth = b"Basic " + base64.b64encode(b"admin:" + password)
        httpd.board = UsbLink(key, args.port, device)
        done = threading.Event()
        threads = []

        def start_worker(fn):
            task = threading.Thread(target=fn, args=(done,), daemon=True)
            task.start()
            threads.append(task)

        def present():
            try:
                return bool(detect(device)) if device else Path(args.port).exists()
            except (StorageError, OSError):
                return False

        def terminate(*_):
            raise SystemExit(0)

        signal.signal(signal.SIGTERM, terminate)
        try:
            if sys.platform == "darwin" and device:
                from usb_host import UsbName
                host = UsbName(httpd, Panel, ROOT / "include/lan_private.h", present)
                start_worker(host.watch)
                if (PIN.parent / "audio-node.json").exists():
                    from usb_audio import AudioSocket
                    audio = AudioSocket(PIN.parent / "audio.sock", httpd.board, present)
                    start_worker(audio.watch)
            httpd.serve_forever()
        finally:
            done.set()
            for task in threads:
                task.join(timeout=3)
            httpd.board.close()
