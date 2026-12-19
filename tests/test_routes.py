import base64
from concurrent.futures import ThreadPoolExecutor
import http.client
import json
import os
from pathlib import Path
import sys
from tempfile import TemporaryDirectory
import threading
import time
import unittest
from unittest.mock import patch, Mock

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "bridge"))
import server
import speech_session as speech
from routers.commands import dispatch
from schemas.command import parse
from services.semantic import SemanticSearch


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
        speech_output = patch.object(server, "SPEECH")
        self.speaker = speech_output.start()
        self.addCleanup(speech_output.stop)
        self.speaker.speak.return_value = {"speaking": True}
        self.speaker.status.return_value = {"speaking": False, "speech_error": ""}

    def call(self, path, body=None, auth=b"admin:fake", csrf=True, board=False, extra=None):
        conn = http.client.HTTPConnection(*self.httpd.server_address, timeout=4)
        headers = {"Authorization": "Basic " + base64.b64encode(auth).decode()}
        if csrf:
            headers["X-SmartBoard"] = "1"
        if board:
            headers["X-Board-Key"] = "BOARD"
        headers.update(extra or {})
        conn.request(
            "GET" if body is None else "POST",
            path,
            body if body is None or isinstance(body, bytes) else json.dumps(body, ensure_ascii=False).encode(),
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
            self.speaker.speak.assert_called_once_with("ответ")
            self.assertTrue(json.loads(data)["speaking"])
        status, data = self.call("/run", {"text": "джарвис проверка связи"})
        self.assertTrue(json.loads(data)["ok"])
        self.speaker.speak.assert_called_once_with("ответ")

    def test_gpt_speaks_only_successful_answers(self):
        with patch.object(server, "CHAT") as chat:
            chat.reply.return_value = {"ok": False, "message": "ошибка"}
            self.call("/run", {"text": "ДжарвисGPT тест"})
            self.speaker.speak.assert_not_called()
            chat.reply.return_value = {"ok": True, "message": "ответ"}
            self.speaker.speak.return_value = {"speaking": False, "speech_error": "нет голоса"}
            status, data = self.call("/run", {"text": "ДжарвисGPT тест"})
            self.assertEqual(status, 200)
            self.assertEqual(json.loads(data)["message"], "ответ")
            self.assertEqual(json.loads(data)["speech_error"], "нет голоса")

    def test_gpt_voice_suppresses_echo_and_can_stop(self):
        headers = {"X-Voice-Session": "a" * 36, "X-Voice-Final": "1"}
        with (patch.object(server, "CHAT") as chat, patch.object(server, "microphone_command") as recognize,
              patch.object(server, "PLAYER") as music):
            chat.reply.return_value = {"ok": True, "message": "готово"}
            recognize.return_value = (parse("Джарвис джи пи ти привет"), "")
            _, data = self.call("/voice-stream", b"xx", extra=headers)
            self.assertTrue(json.loads(data)["executed"])
            self.speaker.speak.assert_called_once_with("готово")
            self.speaker.status.return_value = {"speaking": True}
            self.assertTrue(json.loads(self.call("/speech")[1])["speaking"])
            _, data = self.call("/voice-stream", b"xx", extra=headers)
            self.assertFalse(json.loads(data)["executed"])
            self.assertFalse(json.loads(self.call("/voice", b"xx", board=True)[1])["executed"])
            self.assertEqual(recognize.call_count, 1)
            self.assertEqual(chat.reply.call_count, 1)
            self.assertEqual(self.call("/speech/stop", {}, csrf=False)[0], 403)
            self.speaker.stop.assert_not_called()
            self.assertEqual(self.call("/speech/stop", {})[0], 200)
            self.speaker.stop.assert_called_once()
            music.stop.assert_not_called()

    def test_browser(self):
        self.assertIn(b"dashboard.js", self.call("/")[1])
        self.assertIn(b"Continue with ChatGPT", self.call("/dashboard.js")[1])
        with patch.dict(os.environ, {"SPOTIFY_ACCESS_TOKEN": "private-value"}):
            status, data = self.call("/config")
            self.assertNotIn(b"private-value", data)
            self.assertTrue(json.loads(data)["private_set"]["SPOTIFY_ACCESS_TOKEN"])

    def wait_for_state(self, search, state):
        deadline = time.monotonic() + 2
        while search.state != state and time.monotonic() < deadline:
            time.sleep(0.01)
        self.assertEqual(search.state, state)

    def test_cold_search_does_not_block_exact_commands_or_replay(self):
        release = threading.Event()
        started = threading.Event()

        def loader(source):
            started.set()
            if not release.wait(8):
                raise TimeoutError
            return Mock()

        with (patch.object(server, "SEMANTIC", SemanticSearch()) as search,
              patch("services.semantic.load_encoder", side_effect=loader) as load,
              patch.object(server, "remember_command") as remember):
            try:
                with ThreadPoolExecutor(max_workers=6) as pool:
                    requests = [pool.submit(self.call, "/run", {"text": "Джарвис провкрка связи"})
                                for _ in range(6)]
                    self.assertTrue(started.wait(2))
                    for request in requests:
                        status, body = request.result(timeout=3)
                        self.assertEqual(status, 503)
                        self.assertFalse(json.loads(body)["executed"])
                        self.assertEqual(json.loads(body)["semantic_state"], "loading")
                self.assertEqual(json.loads(self.call("/profile")[1])["semantic_state"], "loading")
                self.assertEqual(load.call_count, 1)
                remember.assert_not_called()
                status, body = self.call("/run", {"text": "Джарвис, проверка связи"})
                self.assertEqual(status, 200)
                self.assertEqual(json.loads(body)["message"], "Связь работает.")
            finally:
                release.set()
            self.wait_for_state(search, "ready")
            remember.assert_called_once_with("проверка связи")

    def test_failed_search_has_cooldown_and_recovery(self):
        with (patch.object(server, "SEMANTIC", SemanticSearch()) as search,
              patch("services.semantic.load_encoder", side_effect=[OSError("private-path"), Mock()]) as load):
            search.start()
            self.wait_for_state(search, "error")
            status, body = self.call("/run", {"text": "Джарвис провкрка связи"})
            self.assertEqual(status, 503)
            self.assertEqual(json.loads(body)["semantic_state"], "error")
            self.assertNotIn(b"private-path", body)
            self.assertEqual(load.call_count, 1)
            self.assertTrue(json.loads(self.call("/run", {"text": "Джарвис проверь связь"})[1])["ok"])
            with patch("services.semantic.time") as clock:
                clock.monotonic.return_value = time.monotonic() + 61
                search.start()
            self.wait_for_state(search, "ready")
            self.assertEqual(load.call_count, 2)

    def test_local_preload_survives_unrelated_settings(self):
        with (TemporaryDirectory() as path, TemporaryDirectory() as other,
              patch.dict(os.environ, {"SMARTBOARD_E5_MODEL": ""}),
              patch.object(server, "SEMANTIC", SemanticSearch()),
              patch.object(server, "save_config"),
              patch("services.semantic.load_encoder") as load):
            server.configure_search({"environment": {"SMARTBOARD_E5_MODEL": path}})
            self.wait_for_state(server.SEMANTIC, "ready")
            first = server.SEMANTIC
            status, _ = self.call("/settings", {"SMARTBOARD_E5_MODEL": path, "OPENAI_MODEL": "test"})
            self.assertEqual(status, 200)
            self.assertIs(first, server.SEMANTIC)
            load.assert_called_once_with(path)
            self.call("/settings", {"SMARTBOARD_E5_MODEL": other})
            self.assertIsNot(first, server.SEMANTIC)
            self.wait_for_state(server.SEMANTIC, "ready")
            self.assertEqual(load.call_count, 2)
