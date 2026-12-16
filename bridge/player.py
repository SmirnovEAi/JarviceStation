"""Play one audio source at a time through the host OS audio output."""
import subprocess
from threading import Lock


class AudioPlayer:
    def __init__(self):
        self.lock = Lock()
        self.process = None
        self.label = ""

    def _terminate(self):
        if self.process is None:
            return
        if self.process.poll() is None:
            self.process.terminate()
            try:
                self.process.wait(timeout=2)
            except subprocess.TimeoutExpired:
                self.process.kill()
                self.process.wait()
        self.process = None

    def _start(self, label, source, confirm_tone=False):
        with self.lock:
            self._terminate()
            cmd = ["ffplay", "-hide_banner", "-loglevel", "error",
                   "-nodisp", "-autoexit", "-vn", "-volume", "70", *source]
            try:
                self.process = subprocess.Popen(cmd, stdin=subprocess.DEVNULL,
                                                stdout=subprocess.DEVNULL,
                                                stderr=subprocess.DEVNULL)
            except FileNotFoundError:
                return {"ok": False, "message": "На мосте не найден ffplay. Установите FFmpeg с ffplay."}
            self.label = label
            if confirm_tone:
                try:
                    code = self.process.wait(timeout=4)
                except subprocess.TimeoutExpired:
                    self._terminate()
                    return {"ok": False, "message": "Тест звука не завершился. Проверьте устройство вывода на компьютере."}
                if code:
                    return {"ok": False, "message": f"ffplay завершил тест с кодом {code}. Проверьте устройство вывода."}
                return {"ok": True, "message": "Тестовый сигнал отправлен на аудиовыход компьютера."}
            return {"ok": True, "message": f"На мост передано воспроизведение: {label}."}

    def tone(self):
        return self._start("тестовый сигнал",
                           ["-f", "lavfi", "-i", "sine=frequency=740:duration=0.5"],
                           confirm_tone=True)

    def file(self, path):
        return self._start(path.name, ["-i", str(path)])

    def stream(self, label, url):
        return self._start(label, ["-rw_timeout", "10000000", "-tls_verify", "1",
                                   "-protocol_whitelist", "https,tcp,tls",
                                   "-i", url])

    def stop(self):
        with self.lock:
            self._terminate()
            return {"ok": True, "message": "Воспроизведение остановлено."}

    def status(self):
        with self.lock:
            if self.process is None:
                return {"ok": True, "message": "Мост готов. Воспроизведения нет."}
            code = self.process.poll()
            if code is None:
                return {"ok": True, "message": f"Плеер запущен: {self.label}."}
            if code == 0:
                return {"ok": True, "message": f"Поток завершён: {self.label}."}
            return {"ok": False, "message": f"Плеер завершился с кодом {code}. Проверьте аудиовыход и источник."}
