import io
import json
import os
from pathlib import Path
import sys
import tempfile
import threading
import time
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "bridge"))
from api import media, remote, tv, yandex_home
from services import pc


class Devices(unittest.TestCase):
    @patch.dict(os.environ, {"SPOTIFY_REFRESH_TOKEN": "first", "SPOTIFY_CLIENT_ID": "client"})
    @patch.object(media, "json_call")
    def test_spotify_refresh_cache(self, call):
        session = media.SpotifySession()
        call.return_value = {"access_token": "access", "expires_in": 3600, "refresh_token": "next"}
        for _ in range(2):
            self.assertEqual(session.token({}), "access")
        call.assert_called_once()
        session.expires = 0
        session.token({})
        self.assertIn(b"refresh_token=next", call.call_args.kwargs["data"])

    @patch.dict(os.environ, {"YANDEX_TV_ID": "tv1", "SMARTBOARD_YANDEX_HOME_TOKEN": "test"})
    def test_yandex_confirmation(self):
        def response(data):
            return io.BytesIO(json.dumps(data).encode())

        cap = {"type": "devices.capabilities.range", "parameters": {"instance": "volume"}}
        info = {"status": "ok", "capabilities": [cap]}
        for status in ("DONE", "ERROR"):
            answer = {
                "status": "ok",
                "devices": [
                    {
                        "id": "tv1",
                        "capabilities": [
                            cap | {"state": {"instance": "volume", "action_result": {"status": status}}}
                        ],
                    }
                ],
            }
            with patch.object(
                yandex_home.OPENER, "open", side_effect=[response(info), response(answer)]
            ) as call:
                if status == "DONE":
                    self.assertTrue(tv.control({}, "яндекс", "тише")["ok"])
                    req = call.call_args.args[0]
                    self.assertEqual(req.full_url, yandex_home.HOME_ACTIONS)
                    state = json.loads(req.data)["devices"][0]["actions"][0]["state"]
                    self.assertEqual(state, {"value": -1, "relative": True, "instance": "volume"})
                else:
                    with self.assertRaises(ValueError):
                        tv.control({}, "яндекс", "тише")

    @patch.dict(
        os.environ, {"HA_URL": "https://ha.example.org", "HA_TOKEN": "x", "SBER_TV_ENTITY": "media_player.tv"}
    )
    @patch.object(tv, "json_call", side_effect=[{"state": "playing"}, []])
    def test_sber(self, call):
        tv.control({}, "сбер", "без звука")
        self.assertTrue(call.call_args.args[0].endswith("/media_player/volume_mute"))
        self.assertEqual(
            call.call_args.kwargs["data"], {"entity_id": "media_player.tv", "is_volume_muted": True}
        )

    @patch.dict(
        os.environ, {"YOUTUBE_API_KEY": "test", "SPOTIFY_ACCESS_TOKEN": "access", "SPOTIFY_REFRESH_TOKEN": ""}
    )
    @patch.object(media, "json_call")
    def test_music(self, call):
        call.return_value = {"items": [{"id": {"videoId": "abcdefghijk"}, "snippet": {"title": "track"}}]}
        self.assertEqual(media.youtube({}, "test")["link"], "https://music.youtube.com/watch?v=abcdefghijk")
        call.return_value = {"tracks": {"items": [{"name": "sample", "id": "a1"}]}}
        media.spotify({}, "track", True)
        self.assertEqual(call.call_args.kwargs["data"], {"uris": ["spotify:track:a1"]})
        self.assertEqual(call.call_args.kwargs["method"], "PUT")

    @patch.dict(os.environ, {"WOL_MAC": "02:01:02:03:04:05", "WOL_INTERFACE": "192.168.9.4/24"})
    @patch("api.remote.socket.socket")
    def test_wol(self, socket):
        remote.wake()
        packet, addr = socket.return_value.__enter__.return_value.sendto.call_args.args
        self.assertEqual(packet, b"\xff" * 6 + bytes.fromhex("020102030405") * 16)
        self.assertEqual(addr, ("192.168.9.255", 9))


class Remote(unittest.TestCase):
    def test_replay_and_tamper(self):
        key = b"k" * 32
        guard = pc.Verifier(key)
        nonce, stamp = "a" * 32, str(int(time.time()))
        headers = {"X-Time": stamp, "X-Nonce": nonce, "X-Mac": pc.signature(key, stamp, nonce, b"one")}
        self.assertFalse(guard.check(headers, b"two"))
        self.assertTrue(guard.check(headers, b"one"))
        self.assertFalse(guard.check(headers, b"one"))
        with patch.object(pc.time, "time", return_value=int(stamp) + 65):
            self.assertFalse(pc.Verifier(key).check(headers, b"one"))

    def test_real_http_pc_task(self):
        with (
            tempfile.TemporaryDirectory() as tmp,
            pc.ThreadingHTTPServer(("127.0.0.1", 0), pc.PCHandler) as httpd,
        ):
            repo = Path(tmp)
            (repo / ".git").mkdir()
            httpd.pc = pc.PC(repo)
            httpd.verifier = pc.Verifier(b"x" * 32)
            threading.Thread(target=httpd.serve_forever, daemon=True).start()
            try:
                local = "http://127.0.0.1:" + str(httpd.server_port)
                with (
                    patch.dict(os.environ, {"PC_URL": local, "PC_KEY": "x" * 32}),
                    patch.object(pc, "run_codex", return_value="result") as codex,
                ):
                    self.assertTrue(remote.pc("status")["ok"])
                    self.assertTrue(remote.pc("code", "task\n  two")["ok"])
                    for _ in range(50):
                        if not httpd.pc.running:
                            break
                        time.sleep(0.01)
                    self.assertEqual(remote.pc("result")["message"], "result")
                    codex.assert_called_once_with(repo.resolve(), "task\n  two", "read-only")
                    self.assertFalse(remote.pc("shell", "whoami")["ok"])
            finally:
                httpd.shutdown()

    @patch.dict(os.environ, {"PC_KEY": "secret", "OPENAI_API_KEY": "another-secret"})
    @patch.object(pc.shutil, "which", return_value="/usr/bin/codex")
    @patch.object(pc.subprocess, "Popen")
    def test_cli_stdin(self, popen, which):
        process = popen.return_value.__enter__.return_value
        process.returncode = 0
        process.communicate.return_value = (b"ok", None)
        prompt = "--help\n$(not-a-command)"
        self.assertEqual(pc.run_codex(Path.cwd(), prompt, "read-only"), "ok")
        self.assertNotIn(prompt, popen.call_args.args[0])
        self.assertNotIn("PC_KEY", popen.call_args.kwargs["env"])
        self.assertNotIn("OPENAI_API_KEY", popen.call_args.kwargs["env"])
        self.assertEqual(process.communicate.call_args.args[0], prompt.encode())
