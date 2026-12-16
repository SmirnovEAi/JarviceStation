import base64
import os
from pathlib import Path
import sys
import unittest
from unittest.mock import Mock, patch
from urllib.request import Request

root = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(root / "bridge"), str(root)]
from tools.configure_vpn import convert
from utils.egress import OpenAITransport
from routers.commands import dispatch


class Network(unittest.TestCase):
    def test_profile(self):
        key = base64.b64encode(b"a" * 32).decode()
        source = f"""[Interface]
PrivateKey = {key}
Address = 10.44.0.2/32
[Peer]
PublicKey = {key}
Endpoint = vpn.example.org:51820
AllowedIPs = 0.0.0.0/0
"""
        self.assertIn("WG_PORT = 51820", convert(source, "10.44.0.1"))
        for bad in (
            source + "PresharedKey = hidden\n",
            source.replace("0.0.0.0/0", "10.44.0.1/32"),
            source.replace("vpn.example.org", 'bad"host'),
            source.replace(key, "invalid"),
        ):
            with self.assertRaises(ValueError):
                convert(bad, "10.44.0.1")

    @patch.dict(os.environ, {"OPENAI_VPN_PROXY": "http://10.44.0.1:3128", "NO_PROXY": "*"})
    def test_tunnel_has_no_direct_fallback(self):
        transport = OpenAITransport()
        req = Request("https://api.openai.com/v1/responses")
        with (
            patch.object(transport.tunnel, "open", side_effect=OSError),
            patch("utils.egress.OPENER.open") as direct,
        ):
            with self.assertRaises(OSError):
                transport.open(req, 5)
            self.assertEqual(req.host, "10.44.0.1:3128")
            self.assertEqual(req._tunnel_host, "api.openai.com")
            direct.assert_not_called()
            with self.assertRaises(ValueError):
                transport.open(Request("https://unauthorized.invalid/"), 5)

    @patch.dict(os.environ, {"PC_WAKE": "usb"})
    def test_board_wake(self):
        board = Mock()
        board.request.return_value = b"OK"
        result = dispatch(
            "Джарвис, включи ПК",
            {"assistant_name": "Джарвис"},
            "admin",
            match=None,
            execute=None,
            board=board,
        )
        self.assertTrue(result["ok"])
        board.request.assert_called_once_with(b"WAKE")
