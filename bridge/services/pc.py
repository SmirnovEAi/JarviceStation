"""Run on the PC only. Listen on loopback behind a private VPN HTTPS endpoint."""

import argparse
import hashlib
import hmac
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import os
from pathlib import Path
import platform
import re
import secrets
import shutil
import signal
import subprocess
import threading
import time

PATH = "/v1/pc"
LIMIT = 32768
ACTIONS = {"code", "status", "lock", "result"}


def signature(key, stamp, nonce, body):
    prefix = f"POST\n{PATH}\n{stamp}\n{nonce}\n".encode()
    return hmac.new(key, prefix + body, hashlib.sha256).hexdigest()


class Verifier:
    def __init__(self, key):
        if len(key) < 32:
            raise ValueError("Нужен отдельный PC_KEY длиной от 32 байт.")
        self.key = key
        self.lock = threading.Lock()
        self.seen = {}

    def check(self, headers, body):
        now = int(time.time())
        stamp = headers.get("X-Time", "")
        nonce = headers.get("X-Nonce", "")
        if (
            not re.fullmatch(r"[0-9]{10}", stamp)
            or abs(int(stamp) - now) > 60
            or not re.fullmatch(r"[a-f0-9]{32}", nonce)
        ):
            return False
        digest = signature(self.key, stamp, nonce, body)
        if not hmac.compare_digest(digest.encode(), headers.get("X-Mac", "").encode()):
            return False
        with self.lock:
            self.seen = {k: v for k, v in self.seen.items() if v >= now}
            if nonce in self.seen or len(self.seen) >= 1024:
                return False
            self.seen[nonce] = int(stamp) + 60
            return True


def lock_screen():
    if os.environ.get("PC_ALLOW_LOCK") != "1":
        raise ValueError("Блокировка отключена на ПК.")
    commands = {
        "Darwin": ["pmset", "displaysleepnow"],
        "Windows": ["rundll32.exe", "user32.dll,LockWorkStation"],
        "Linux": ["loginctl", "lock-session"],
    }
    system = platform.system()
    if system not in commands:
        raise ValueError("Эта ОС не поддерживается.")
    subprocess.run(
        commands[system], timeout=6, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    return (
        "Экран погашен. Блокировка зависит от настроек macOS."
        if system == "Darwin"
        else "Запрошена блокировка."
    )


def run_codex(repo, prompt, sandbox):
    binary = shutil.which("codex")
    if not binary:
        raise ValueError("На ПК не найден Codex CLI.")
    args = [
        binary,
        "exec",
        "--ephemeral",
        "--ignore-user-config",
        "--sandbox",
        sandbox,
        "--color",
        "never",
        "-C",
        str(repo),
        "-",
    ]
    # Do not let a task inherit bridge keys, provider tokens or the PC signing key.
    env = {
        k: os.environ[k]
        for k in (
            "PATH",
            "HOME",
            "USER",
            "TMPDIR",
            "LANG",
            "USERPROFILE",
            "APPDATA",
            "LOCALAPPDATA",
            "SystemRoot",
            "TEMP",
            "TMP",
        )
        if k in os.environ
    }
    with subprocess.Popen(
        args,
        cwd=repo,
        stdin=subprocess.PIPE,
        stdout=subprocess.PIPE,
        stderr=subprocess.DEVNULL,
        env=env,
        start_new_session=os.name == "posix",
    ) as process:
        try:
            stdout, _ = process.communicate(prompt.encode(), timeout=600)
        except subprocess.TimeoutExpired:
            if os.name == "posix":
                os.killpg(process.pid, signal.SIGKILL)
            else:
                process.kill()
            process.communicate()
            raise ValueError("Превышено время выполнения Codex.") from None
        if process.returncode:
            raise ValueError("Codex вернул ошибку. Проверьте авторизацию и рабочую папку ПК.")
    return stdout.decode(errors="replace").strip()[-3000:] or "Задача выполнена."


class PC:
    def __init__(self, repo, write=False):
        self.repo = repo.resolve(strict=True)
        if not (self.repo / ".git").exists():
            raise ValueError("Укажите рабочую папку Git.")
        self.sandbox = "workspace-write" if write else "read-only"
        self.lock = threading.Lock()
        self.running = False
        self.last = {"ok": True, "message": "Задач ещё не было."}

    def worker(self, prompt):
        try:
            reply = {"ok": True, "message": run_codex(self.repo, prompt, self.sandbox)}
        except ValueError as exc:
            reply = {"ok": False, "message": str(exc)}
        except Exception:
            reply = {"ok": False, "message": "Не удалось выполнить задачу на ПК."}
        with self.lock:
            self.last, self.running = reply, False

    def execute(self, action, prompt=""):
        if (
            not isinstance(action, str)
            or action not in ACTIONS
            or not isinstance(prompt, str)
            or len(prompt) > 4096
            or bool(prompt.strip()) != (action == "code")
        ):
            raise ValueError("Недопустимая команда ПК.")
        if action == "lock":
            return {"ok": True, "message": lock_screen()}
        with self.lock:
            if action == "status":
                return {
                    "ok": True,
                    "message": "ПК доступен. Codex " + ("занят." if self.running else "свободен."),
                }
            if action == "result":
                return self.last
            if self.running:
                return {"ok": False, "message": "Codex уже работает."}
            task = secrets.token_hex(4)
            self.running = True
            self.last = {"ok": True, "message": f"Задача {task} в работе."}
            threading.Thread(target=self.worker, args=(prompt,), daemon=True).start()
            return {"ok": True, "message": f"Codex принял задачу {task}. Скажите «Джарвис, результат кода»."}


class PCHandler(BaseHTTPRequestHandler):
    timeout = 8

    def log_message(self, *args):
        pass

    def do_POST(self):
        try:
            size = int(self.headers.get("Content-Length", "0"))
            if self.path != PATH or not 0 < size <= LIMIT:
                return self.send_error(400)
            body = self.rfile.read(size)
            if len(body) != size or not self.server.verifier.check(self.headers, body):
                return self.send_error(403)
            data = json.loads(body)
            if not isinstance(data, dict) or set(data) != {"action", "prompt"}:
                return self.send_error(400)
            result = self.server.pc.execute(data["action"], data["prompt"])
        except (ValueError, OSError, subprocess.SubprocessError):
            result = {"ok": False, "message": "ПК отклонил запрос. Проверьте настройки агента."}
        raw = json.dumps(result, ensure_ascii=False).encode()
        self.send_response(200)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(raw)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(raw)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--repo", required=True, type=Path)
    parser.add_argument("--write", action="store_true")
    parser.add_argument("--port", type=int, default=8791)
    args = parser.parse_args()
    with ThreadingHTTPServer(("127.0.0.1", args.port), PCHandler) as server:
        server.verifier = Verifier(os.environ.get("PC_KEY", "").encode())
        server.pc = PC(args.repo, args.write)
        server.serve_forever()


if __name__ == "__main__":
    main()
