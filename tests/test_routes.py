import base64
import http.client
import json
import os
from pathlib import Path
import sys
import threading
import unittest
from unittest.mock import patch, Mock

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "bridge"))
import server
import speech_session as speech
from routers.commands import dispatch
from schemas.command import parse


def route(text, role="admin", **kwargs):
    return dispatch(
        text, server.DEFAULT, role, match=Mock(return_value=(None, 0)), execute=server.execute, **kwargs
    )


class Routes(unittest.TestCase):
    @patch("routers.commands.tv.control", return_value={"ok": True})
    def test_tv_beats_music_prefix(self, tv):
        route("Джарвис, включи Сбер ТВ")
        tv.assert_called_once_with(server.DEFAULT, "сбер", "включи")
        route("Джарвис, яндекс тв тише")
        tv.assert_called_with(server.DEFAULT, "яндекс", "тише")

    def test_exact_prompt(self):
        chat = Mock()
        chat.reply.return_value = {"ok": True}
        prompt = 'Сравни   C++ и C#.\n    print("ДжарвисCode") ' + "аб" * 800
        for wake in ["ДжарвисGPT", "Jarvis GPT", "джарвис джи пи ти", "ДжарвисГПТ"]:
            route(wake + ", " + prompt, chat=chat)
            chat.reply.assert_called_with(prompt, os.getenv("OPENAI_MODEL", ""))

    def test_no_semantic_agent(self):
        old = {"kind": "openai", "phrases": ["включи свет"], "name": "GPT"}
        execute = Mock()
        answer = dispatch(
            "Джарвис включи свет",
            server.DEFAULT | {"actions": [old]},
            "admin",
            match=lambda *_: (None, 0),
            execute=execute,
        )
        self.assertFalse(answer["ok"])
        execute.assert_not_called()
        self.assertIsNone(parse("ДжарвисGPTвключи лампу"))
        self.assertFalse(route("ДжарвисCode")["ok"])
        self.assertFalse(route("ДжарвисGPT")["ok"])
        self.assertTrue(route("Джарвис, проверка связи")["ok"])
        self.assertTrue(route("проверка связи", "board", bare=True)["ok"])
        self.assertFalse(route("проверка связи")["ok"])
        with self.assertRaises(ValueError):
            route("ДжарвисGPT " + "x" * 4096)

    @patch("routers.commands.remote.pc", return_value={"ok": True})
    def test_remote_roles(self, pc):
        with patch.dict(os.environ, {"PC_ALLOW_BOARD": "0"}):
            for role in ["operator", "board"]:
                with self.assertRaises(ValueError):
                    route("ДжарвисCode тест", role)
            pc.assert_not_called()
        with patch.dict(os.environ, {"PC_ALLOW_BOARD": "1"}):
            route("Джарвис код   исправь   тест", "board")
        pc.assert_called_once_with("code", "исправь   тест")

    def test_voice_whole_sentence(self):
        tokens = "джарвис джи пи ти стоп музыка".split()
        fake = [
            {"text": " ".join(tokens), "result": [{"start": i, "end": i + 0.9} for i in range(len(tokens))]}
        ]
        settings = server.DEFAULT | {"speaker_mode": "one_speaker"}
        with patch.object(speech, "recognize", return_value=fake):
            self.assertIsNone(speech.microphone_command("a", b"", settings, False, lambda _: True)[0])
            result, _ = speech.microphone_command("a", b"", settings, True, lambda _: True)
        self.assertEqual((result.route, result.tail), ("gpt", "стоп музыка"))

    def test_separate_wake_preserves_route(self):
        with (
            patch.object(
                speech, "recognize", side_effect=[[{"text": "джарвис код"}], [{"text": "проверь код"}]]
            ),
            patch.object(speech, "speaker_vector", return_value=[1, 0]),
            patch.object(speech, "voiced_pitch", return_value=100),
        ):
            self.assertIsNone(speech.microphone_command("s", b"xx", server.DEFAULT, True, lambda _: False)[0])
            command, _ = speech.microphone_command("s", b"xx", server.DEFAULT, True, lambda _: False)
        self.assertEqual(command.route, "code")
        self.assertNotIn("s", speech.WAKE)


class HTTP(unittest.TestCase):
    def setUp(self):
        self.httpd = server.ThreadingHTTPServer(("127.0.0.1", 0), server.Handler)
        self.httpd.dashboard_credentials = {"admin": b"admin:fake", "operator": b"op:fake"}
        self.httpd.board_key = b"BOARD"
        threading.Thread(target=self.httpd.serve_forever, daemon=True).start()
        self.addCleanup(self.httpd.server_close)
        self.addCleanup(self.httpd.shutdown)
        config = patch.object(server, "read_config", return_value=server.DEFAULT)
        config.start()
        self.addCleanup(config.stop)

    def call(self, path, body=None, auth=b"admin:fake", csrf=True, board=False):
        conn = http.client.HTTPConnection(*self.httpd.server_address, timeout=4)
        headers = {"Authorization": "Basic " + base64.b64encode(auth).decode()}
        if csrf:
            headers["X-SmartBoard"] = "1"
        if board:
            headers["X-Board-Key"] = "BOARD"
        conn.request(
            "GET" if body is None else "POST",
            path,
            None if body is None else json.dumps(body, ensure_ascii=False).encode(),
            headers,
        )
        res = conn.getresponse()
        data = res.read()
        conn.close()
        return res.status, data

    def test_guards(self):
        self.assertEqual(self.call("/auth/start", {}, csrf=False)[0], 403)
        self.assertEqual(self.call("/auth/start", {}, board=True)[0], 403)
        self.assertEqual(self.call("/auth/start", {}, auth=b"op:fake")[0], 403)
        self.assertEqual(self.call("/config", auth=b"op:fake")[0], 403)
        self.assertEqual(self.call("/settings", {"OPENAI_API_KEY": "bad"}, board=True)[0], 403)
        self.assertEqual(self.call("/profile", auth=b"none")[0], 401)
        self.assertEqual(self.call("/run", {"text": "ДжарвисCode запусти"}, auth=b"op:fake")[0], 400)

    def test_authenticated_run(self):
        with patch.object(server, "CHAT") as chat:
            chat.reply.return_value = {"ok": True, "message": "ответ"}
            prompt = "какой язык?\n" + "ю" * 3000
            status, data = self.call("/run", {"text": "ДжарвисGPT " + prompt}, board=True)
            self.assertEqual(status, 200)
            self.assertEqual(json.loads(data)["message"], "ответ")
            self.assertNotIn(prompt.encode(), data)
            self.assertEqual(chat.reply.call_args.args[0], prompt)
        status, data = self.call("/run", {"text": "джарвис проверка связи"})
        self.assertTrue(json.loads(data)["ok"])

    def test_browser(self):
        self.assertIn(b"dashboard.js", self.call("/")[1])
        self.assertIn(b"Continue with ChatGPT", self.call("/dashboard.js")[1])
        with patch.dict(os.environ, {"SPOTIFY_ACCESS_TOKEN": "private-value"}):
            status, data = self.call("/config")
            self.assertNotIn(b"private-value", data)
            self.assertTrue(json.loads(data)["private_set"]["SPOTIFY_ACCESS_TOKEN"])
