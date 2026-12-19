"""Optional localhost transport to the same C3 panel. No command dispatch or audio on PC."""
import argparse
import base64
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import hmac
import json
import os
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parent
sys.path.insert(0, str(ROOT.parent / "bridge"))
from board_storage import BoardStorage, StorageError

PAGE = (ROOT / "src/page.h").read_bytes().split(b'R"page(', 1)[1].split(b')page"', 1)[0]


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
        if self.headers.get("Host") not in {"127.0.0.1:8787", "localhost:8787"}:
            return self.reply(403)
        if not hmac.compare_digest(self.headers.get("Authorization", "").encode(), self.server.auth):
            return self.reply(401)
        if self.command == "GET" and self.path == "/":
            return self.reply(200, PAGE, "text/html")
        if self.command != "POST" or self.path != "/station":
            return self.reply(404)
        if self.headers.get("X-SmartBoard") != "1":
            return self.reply(403)
        try:
            size = int(self.headers.get("Content-Length", "0"))
            if not 0 < size <= 7200:
                return self.reply(413)
            data = forward(self.server.board, self.rfile.read(size))
        except (StorageError, ValueError, OSError):
            return self.reply(503, json.dumps({"message": "Нет ответа C3 по USB."}).encode())
        self.reply(200, data)

    do_GET = do_POST = route


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--port", required=True, help="Serial device path")
    args = parser.parse_args()
    key = os.environ["SMARTBOARD_KEY"].encode()
    password = os.environ["SMARTBOARD_ADMIN_PASSWORD"].encode()
    if len(key) < 20 or len(password) < 12:
        parser.error("Set SMARTBOARD_KEY and SMARTBOARD_ADMIN_PASSWORD")
    with ThreadingHTTPServer(("127.0.0.1", 8787), Panel) as httpd:
        httpd.auth = b"Basic " + base64.b64encode(b"admin:" + password)
        httpd.board = BoardStorage(args.port, key)
        try:
            httpd.serve_forever()
        finally:
            httpd.board.close()
