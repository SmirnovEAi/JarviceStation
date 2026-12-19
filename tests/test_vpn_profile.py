import base64
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class VpnProfile(unittest.TestCase):
    def test_profile_formats_and_routes(self):
        with tempfile.TemporaryDirectory() as tmp:
            test = Path(tmp) / 'vpn-test'
            subprocess.run(['c++', '-std=c++11', '-Wall', '-Wextra', '-I', str(ROOT / 'ESP32Station/include'),
                            str(ROOT / 'tests/vpn_profile.cpp'), '-o', str(test)], check=True)
            uri = f"wireguard://{'B'*42}A%3D@test.example:51820?publickey={'C'*42}A%3D&address=10.0.0.2%2F32"
            data = base64.b64encode(("vless://dummy\n" + uri).encode())
            subprocess.run([str(test)], input=data, check=True)

    def test_status_has_no_key_fields(self):
        station = ROOT / 'ESP32Station/src'
        status = (station / 'station_vpn.h').read_text().split('void status(')[1]
        self.assertNotIn('prefs::get(', status)
        self.assertNotIn('netif_set_default(', (station / 'tunnel.h').read_text())
        self.assertNotIn('vpnURL', (station / 'journal.h').read_text())
        self.assertNotIn('vpnProfile', (station / 'journal.h').read_text())
        self.assertIn('type="password" id="vpnURL"', (station / 'page.h').read_text())
