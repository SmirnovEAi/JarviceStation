"""Speak ChatGPT replies on the Mac. Keep prompts and answers out of argv and files."""
import re
import subprocess
import threading
import time

UNAVAILABLE = "Не удалось озвучить ответ. Проверьте русский голос Milena в macOS."
ECHO_TAIL = 1.1


def spoken_text(text):
    text = re.sub(r"```.*?(?:```|\Z)", " Пример кода на экране. ", text, flags=re.S)
    text = re.sub(r"\[([^\[\]\n]+)\]\(https?://[^)\s]+\)", r"\1", text)
    text = re.sub(r"https?://\S+", "ссылка на экране", text)
    # Never let a model response supply Apple's embedded [[speech commands]].
    text = re.sub(r"[\[\]<>*`#\x00]", " ", text)
    return " ".join(text.split())


class SpeechOutput:
    def __init__(self):
        self._lock = threading.Lock()
        self._process = None
        self._quiet_until = 0
        self._error = ""

    def status(self):
        with self._lock:
            return {"speaking": self._process is not None or time.monotonic() < self._quiet_until,
                    "speech_error": self._error}

    def _stop_locked(self):
        if self._process is not None:
            self._process.terminate()
            self._process = None
            self._quiet_until = time.monotonic() + ECHO_TAIL
        self._error = ""

    def stop(self):
        with self._lock:
            self._stop_locked()

    def speak(self, text):
        data = spoken_text(text).encode("utf-8")
        if not data:
            return {"speaking": False}
        with self._lock:
            self._stop_locked()
            try:
                proc = subprocess.Popen(
                    ["/usr/bin/say", "-v", "Milena", "-f", "-"], stdin=subprocess.PIPE,
                    stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                )
            except OSError:
                self._error = UNAVAILABLE
                return {"speaking": False, "speech_error": self._error}
            self._process = proc
            # communicate() may block for the duration of a long answer.
            threading.Thread(target=self._finish, args=(proc, data), daemon=True).start()
        return {"speaking": True}

    def _finish(self, proc, data):
        try:
            proc.communicate(input=data, timeout=1800)
        except (OSError, subprocess.TimeoutExpired):
            proc.kill()
            proc.wait()
        finally:
            with self._lock:
                if self._process is proc:
                    self._process = None
                    self._quiet_until = time.monotonic() + ECHO_TAIL
                    if proc.returncode:
                        self._error = UNAVAILABLE
