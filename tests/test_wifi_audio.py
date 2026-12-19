"""No audio hardware, real speech, Bluetooth or service credentials required."""
import json
from pathlib import Path
import struct
import subprocess
import sys
import unittest

from cryptography.hazmat.primitives.ciphers.aead import AESGCM
from cryptography.exceptions import InvalidTag

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "ESP32Station" / "clients"))
import audio_node as node


class Radio(unittest.TestCase):
    def test_transport(self):
        aes = AESGCM(AESGCM.generate_key(256))
        packet = node.encode(aes, b"boardOne", b"test")
        self.assertEqual(node.decode(aes, b"boardOne", packet), b"test")
        with self.assertRaises(InvalidTag):
            node.decode(aes, b"boardTwo", packet)
        with self.assertRaises(InvalidTag):
            node.decode(aes, b"boardOne", packet[:-1] + bytes([packet[-1] ^ 1]))

    def test_inventory(self):
        hw = [dict(name="Test", index=i, max_input_channels=1, max_output_channels=2)
              for i in [1, 2]]
        peers = [dict(name="Test", id="aabbcc", connected=False),
                 dict(name="Test", id="ccddee", connected=True)]
        inv = node.inventory(hw, peers, True)
        self.assertEqual([v[1] for v in inv.values()], list("ioiobc"))
        self.assertEqual(len(node.inventory(hw, peers, False)), 4)
        self.assertEqual(len(node.inventory(hw*8, peers, True)), 8)

    def test_phrase(self):
        clip = node.Clip()
        quiet = bytes(800)
        loud = struct.pack("<400h", *([1400, -1400]*200))
        for i in range(8):
            clip.feed(quiet, i*.05)
        self.assertFalse(clip.number)
        for i in range(30):
            clip.feed(loud, 1+i*.05)
        self.assertEqual(clip.started, 1)
        self.assertFalse(clip.ready)
        for i in range(15):
            clip.feed(quiet, 2.5+i*.05)
        self.assertTrue(clip.ready)
        self.assertEqual(clip.data[:3200], bytes(3200))
        self.assertEqual(clip.data[3200:4000], loud)
        clip.feed(quiet, 20)
        self.assertFalse(clip.number)

    def test_chunk_retransmit_and_drop(self):
        a = node.Audio.__new__(node.Audio)
        a.clips = dict(cafe=node.Clip())
        a.clips["cafe"].number = 5
        a.clips["cafe"].data = b"ac" * 16000
        a.clips["cafe"].ready = True
        msg = dict(take=5, mic="cafe", offset=100)
        first = a.report(msg, 1)
        self.assertEqual(a.report(msg, 2), first)
        self.assertEqual(len(node.base64.b64decode(first["data"])), 840)
        a.select = lambda _: None
        a.pending = None
        a.control(dict(discard=[5]))
        self.assertFalse(a.clips["cafe"].number)

    def test_fanout(self):
        a = node.Audio.__new__(node.Audio)
        a.last_frame, a.frames = None, 0
        a.buffers = dict(one=bytearray(), two=bytearray())
        for frame in [5, 5, 4, 6]:
            a.playback(b"P"+struct.pack("<I",frame)+b"BA"*8)
        self.assertEqual(a.frames, 2)
        self.assertEqual(a.buffers["one"], b"BA"*16)
        self.assertEqual(a.buffers["two"], a.buffers["one"])

    def test_browser_capture_has_amplitude(self):
        page = (ROOT / "ESP32Station/src/page.h").read_text()
        capture = page[page.index("function capture("):page.index("async function activate(")]
        program = """
const recordings=new Map(),running=true,paused=false,crypto=require('crypto').webcrypto;
""" + capture + """
for(let i=0;i<8;i++)capture("a",new Float32Array(400).fill(.25));
for(let i=0;i<14;i++)capture("a",new Float32Array(400));
console.log(JSON.stringify(Array.from(recordings.get("a").done.slice(0,2))));
"""
        result = subprocess.check_output(["node", "-e", program])
        self.assertEqual(json.loads(result), [8192, 8192])
