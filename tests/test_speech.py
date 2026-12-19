from pathlib import Path
import sys
import threading
import unittest
from unittest.mock import Mock, patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "bridge"))
from services.speech import SpeechOutput, spoken_text


class SpeechTests(unittest.TestCase):
    def test_text_without_markdown_or_voice_commands(self):
        text = "**Привет** [сайт](https://example.org) [[rate 200]] ```print(5)```"
        self.assertEqual(spoken_text(text), "Привет сайт rate 200 Пример кода на экране.")

    @patch("services.speech.subprocess.Popen", side_effect=FileNotFoundError)
    def test_no_voice(self, popen):
        speech = SpeechOutput()
        self.assertTrue(speech.speak("ответ")["speech_error"])
        self.assertFalse(speech.status()["speaking"])

    @patch("services.speech.subprocess.Popen")
    def test_private_stdin_interrupt_and_echo_tail(self, popen):
        speaking = SpeechOutput()
        first, second = Mock(), Mock()
        popen.side_effect = [first, second]
        events = [threading.Event(), threading.Event()]
        for process, event in zip((first, second), events):
            process.communicate.side_effect = lambda done=event, **kwargs: done.wait(3)
            process.terminate.side_effect = event.set
            self.addCleanup(event.set)
        with patch("services.speech.time") as clock:
            clock.monotonic.return_value = 10
            self.assertTrue(speaking.speak("первый ответ")["speaking"])
            self.assertNotIn("первый ответ", str(popen.call_args))
            self.assertTrue(speaking.speak("следующий")["speaking"])
            first.terminate.assert_called_once()
            self.assertTrue(speaking.status()["speaking"])
            speaking.stop()
            second.terminate.assert_called_once()
            self.assertTrue(speaking.status()["speaking"])
            clock.monotonic.return_value = 12
            self.assertFalse(speaking.status()["speaking"])
