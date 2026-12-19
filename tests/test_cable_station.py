"""Exercise local USB transports and quick settings with no ESP, cloud or microphone."""
import base64
import json
from pathlib import Path
import socket
import subprocess
import sys
import threading
import unittest
from unittest.mock import Mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "ESP32Station"))
import usb_audio
import usb_host
from clients.audio_node import Audio, Clip
from usb_panel import PAGE


class MacCable(unittest.TestCase):
    def test_audio_channel_excludes_admin_actions(self):
        raw = json.dumps(dict(id="abcdef", op="run", text="private", values={"speech": "test"},
                              voice=[["cab1", 76, 123, 0]])).encode()
        packet = json.loads(base64.b64decode(usb_audio.encode_frame(raw)))
        self.assertEqual(packet, dict(id="abcdef", op="usbNode", voice=[["cab1", 76, 123, 0]]))
        for bad in (b'[]', b'{"op":"node"}', b'{"id":123}',
                    json.dumps(dict(id="1234", data="a" * 3200)).encode()):
            with self.assertRaises(ValueError):
                usb_audio.encode_frame(bad)

    def test_audio_exchange(self):
        board = Mock()
        reply = b'{"ok":true,"use":["abc1"]}'
        board.request.return_value = b"DATA " + base64.b64encode(reply)
        server = usb_audio.AudioSocket(None, board, lambda: True)
        client, station = socket.socketpair()
        with client, station:
            client.settimeout(2)
            worker = threading.Thread(target=server.session, args=(station, threading.Event()))
            worker.start()
            client.sendall(b'{"id":"abcd","listening":true}\n')
            self.assertEqual(client.recv(1024), reply + b"\n")
            client.shutdown(socket.SHUT_WR)
            worker.join(3)
            self.assertFalse(worker.is_alive())
            self.assertTrue(board.request.call_args.kwargs["audio"])

    def test_loopback_enforced_on_both_ends(self):
        request = Mock()
        for source, local, ok in [("127.0.0.1", "127.0.0.1", True),
                                  ("192.0.2.1", "127.0.0.1", False),
                                  ("127.0.0.1", "192.0.2.4", False)]:
            request.getsockname.return_value = (local, 443)
            self.assertEqual(usb_host.LocalOnly.verify_request(None, request, (source, 1)), ok)

    def test_zero_input_and_transport_block_size(self):
        audio = Audio.__new__(Audio)
        clip = Clip()
        audio.clips = {"cafe": clip}
        audio.signal, audio.denied = {"cafe": 1.0}, set()
        clip.number, clip.ready, clip.data = 45, True, bytes(2300)
        state = dict(take=45, mic="cafe", offset=0)
        usb = audio.report(state, 6.0, block=1800)
        self.assertTrue(usb["inputError"] and usb["listening"])
        self.assertEqual(len(base64.b64decode(usb["data"])), 1800)
        self.assertLess(len(usb_audio.encode_frame(json.dumps(dict(usb, id="abcd")).encode())), 3950)
        audio.signal["cafe"] = 6.0
        udp = audio.report(state, 6.0)
        self.assertFalse(udp["inputError"])
        self.assertEqual(len(base64.b64decode(udp["data"])), 840)

    def test_name_and_drawer(self):
        page = PAGE.decode()
        modal = page[page.index('<dialog id="shade"'):page.index('</dialog>')]
        for name in ("wifi", "vpn", "ble", "connections", "hardware"):
            self.assertIn(f'<section id="{name}"', modal)
        self.assertIn("link.href='https://jarvice.local/'", page)
        self.assertNotIn("'https://'+d.ip", page)
        self.assertIn("shade.showModal()", page)
        self.assertIn("if(next!=='connections')endTest()", page)

    def test_meter_stops_late_permission(self):
        page = PAGE.decode()
        meter = page[page.index("let meterTest="):page.index("shade.addEventListener('close'")]
        program = """
const assert=require('node:assert/strict');
const window={isSecureContext:true},fields={},$=key=>fields[key]??={};
let release,closed=0,stopped=0;
const navigator={mediaDevices:{getUserMedia:()=>new Promise(done=>release=done)}};
class AudioContext{async resume(){} async close(){closed++}}
""" + meter + """
(async()=>{
 const check=checkLocalMic();await Promise.resolve();
 endTest();
 release({getTracks:()=>[{stop:()=>stopped++}]});
 await check;
 assert.equal(closed,1);assert.equal(stopped,1);assert.equal(meterTest,null);
})().catch(e=>{console.error(e);process.exitCode=1});
"""
        subprocess.run(["node"], input=program, text=True, timeout=6, check=True)
