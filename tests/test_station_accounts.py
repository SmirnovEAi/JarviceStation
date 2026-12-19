"""No service credentials or physical boards. Exercise the one-off migration and loopback protocol."""
import base64
import contextlib
import http.client
import http.server
import io
import json
import os
from pathlib import Path
import sys
import tempfile
import threading
import unittest
from unittest.mock import Mock
from urllib.parse import urlsplit

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "ESP32Station"))
import import_session
import return_once


class StationAccounts(unittest.TestCase):
    def test_one_way_import(self):
        b = Mock()
        b.request.return_value = b"OK"
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "host.json"
            key = os.urandom(32)
            path.write_text(json.dumps({"key": key.hex()}))
            path.chmod(0o644)
            with self.assertRaises(ValueError):
                import_session.migrate(b, path)
            b.request.assert_not_called()
            path.chmod(0o600)
            import_session.migrate(b, path)
            b.request.assert_called_once_with(b"STATION", base64.b64encode(bytes([165]) + key))
            b.request.return_value = b"ERROR IMPORT"
            with self.assertRaises(RuntimeError):
                import_session.migrate(b, path)

    def test_loopback(self):
        with http.server.HTTPServer(("127.0.0.1", 0), return_once.Receiver) as listener:
            t = threading.Thread(target=listener.serve_forever, daemon=True)
            t.start()
            try:
                def get(path, host=None):
                    c = http.client.HTTPConnection(*listener.server_address, timeout=2)
                    c.request("GET", path, headers={"Host": host} if host else {})
                    r = c.getresponse()
                    r.read()
                    c.close()
                    return r.status, r.getheader("Location")
                log = io.StringIO()
                with contextlib.redirect_stderr(log):
                    self.assertEqual(get("/auth/callback?state=s&code=x", "wrong.host")[0], 403)
                    self.assertEqual(get("/auth/callback?code=demo")[0], 400)
                    self.assertEqual(get("/auth/callback?state=s&code=a&code=b")[0], 400)
                    self.assertEqual(get("/auth/callback?state=s&code=a&access_token=z")[0], 400)
                    status, url = get("/auth/callback?code=dummy&state=once&client_id=c&other=n")
                    self.assertEqual(status, 303)
                    self.assertEqual(urlsplit(url).query, "")
                    self.assertEqual(url, "https://jarvice.local/#return=code=dummy&state=once&client_id=c")
                self.assertEqual(log.getvalue(), "")
            finally:
                listener.shutdown()
                t.join(2)
            # The handler marks receipt after sending the redirect headers.
            self.assertTrue(listener.received)

    def test_separation(self):
        base = ROOT / "ESP32Station/src"
        page = (base / "page.h").read_text()
        logs = (base / "journal.h").read_text()
        for secret in ("refresh_token", "code_verifier", "id_token", "access_token"):
            self.assertNotIn(secret, page)
            self.assertNotIn(secret, logs)
        for sink in ("localStorage", "document.cookie", "console.log"):
            self.assertNotIn(sink, page)
        for op in ("authStart", "authFinish", "authCheck", "authExit", "events", "clearEvents"):
            self.assertIn(op, page)
        self.assertNotIn("prompt", logs)
        self.assertNotIn("result", logs)
        self.assertNotIn("AUTHGET", (ROOT / "ESP32Station/import_session.py").read_text())
