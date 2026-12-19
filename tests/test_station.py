import base64
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import Mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "ESP32Station"))
import usb_panel


class Station(unittest.TestCase):
    def test_native_commands(self):
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "routes"
            subprocess.run(["c++", "-std=c++11", "-I", str(ROOT / "ESP32Station/include"),
                            "-o", str(exe), str(ROOT / "tests/station_routes.cpp")], check=True)
            subprocess.run([str(exe)], check=True)

    def test_transport(self):
        fake = Mock()
        raw = json.dumps({"op": "run", "text": "Джарвис, проверка связи"}).encode()
        fake.request.return_value = b"DATA " + base64.b64encode(b'{"ok":true}')
        self.assertTrue(json.loads(usb_panel.forward(fake, raw))["ok"])
        fake.request.assert_called_once_with(b"STATION", base64.b64encode(raw))
        fake.request.return_value = b"ERROR"
        with self.assertRaises(usb_panel.StorageError):
            usb_panel.forward(fake, raw)

    def test_page(self):
        self.assertIn(b"SSID", usb_panel.PAGE)
        self.assertIn(b'type="password"', usb_panel.PAGE)
        self.assertNotIn(b"localhost", usb_panel.PAGE)
        script = usb_panel.PAGE.split(b"<script>")[1].split(b"</script>")[0]
        subprocess.run(["node", "--check"], input=script, check=True)
