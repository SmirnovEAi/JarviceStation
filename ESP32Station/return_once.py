"""One-time loopback return. Never accept tokens, invoke providers or persist credentials."""
import http.server
import time
from urllib.parse import urlsplit, parse_qsl, urlencode
import webbrowser

SITE = "https://jarvice.local/"
PORT = 1455


class Receiver(http.server.BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def do_GET(self):
        path = urlsplit(self.path)
        if (self.client_address[0] != "127.0.0.1" or
                self.headers.get("Host") != f"127.0.0.1:{self.server.server_port}" or
                path.path != "/auth/callback" or path.scheme or path.netloc or len(path.query) > 5000):
            return self.send_error(403)
        try:
            pairs = parse_qsl(path.query, keep_blank_values=True, max_num_fields=16, errors="strict")
            params = dict(pairs)
            if (len(pairs) != len(params) or not params.get("state") or
                    not (params.get("code") or params.get("error")) or
                    set(params) & {"access_token", "refresh_token", "id_token"}):
                return self.send_error(400)
        except ValueError:
            return self.send_error(400)
        qs = urlencode({k: params[k] for k in ("code", "state", "client_id", "error") if k in params})
        # A fragment is not part of the HTTP request line. The authenticated
        # station page removes it and posts the values to its original board.
        self.send_response(303)
        self.send_header("Referrer-Policy", "no-referrer")
        self.send_header("Cache-Control", "no-store")
        self.send_header("Content-Length", "0")
        self.send_header("Location", SITE + "#return=" + qs)
        self.end_headers()
        self.server.received = True


def main():
    with http.server.HTTPServer(("127.0.0.1", PORT), Receiver) as listener:
        listener.received = False
        listener.timeout = 1
        webbrowser.open(SITE + "#signin")
        print("В открывшейся панели нажмите Continue with ChatGPT. Ожидаю возврата до 5 минут.")
        deadline = time.monotonic() + 300
        while not listener.received and time.monotonic() < deadline:
            listener.handle_request()
        print("Откройте результат на плате." if listener.received else "Время ожидания истекло.")


if __name__ == "__main__":
    main()
