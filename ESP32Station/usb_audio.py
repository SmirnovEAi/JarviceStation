"""Private local transport for the Mac audio process. Only usbNode frames pass."""
import base64
import json
import os
import socket
import stat


def encode_frame(raw):
    packet = json.loads(raw)
    if not isinstance(packet, dict) or not isinstance(packet.get("id"), str):
        raise ValueError
    keys = ("id", "name", "dev", "voice", "frames", "played", "note", "ack",
            "clip", "offset", "data", "hearing", "listening", "inputError")
    data = {k: packet[k] for k in keys if k in packet}
    data["op"] = "usbNode"
    payload = json.dumps(data, ensure_ascii=False, separators=(",", ":")).encode()
    if len(payload) > 3000:
        raise ValueError
    return base64.b64encode(payload)


class AudioSocket:
    def __init__(self, path, board, present):
        self.path, self.board, self.present = path, board, present

    def session(self, conn, done):
        conn.settimeout(2)
        with conn.makefile("rb") as incoming:
            while not done.is_set():
                raw = incoming.readline(4400)
                if not raw.endswith(b"\n"):
                    return
                record = self.board.request(b"STATION", encode_frame(raw), audio=True)
                if not record.startswith(b"DATA "):
                    return
                reply = base64.b64decode(record[5:], validate=True)
                if not json.loads(reply).get("ok"):
                    return
                conn.sendall(reply + b"\n")

    def watch(self, done):
        directory = self.path.parent.stat()
        if directory.st_uid != os.getuid() or directory.st_mode & 0o077:
            return
        if self.path.exists() and not stat.S_ISSOCK(self.path.lstat().st_mode):
            return
        while not done.is_set():
            if not self.present():
                done.wait(1)
                continue
            try:
                self.path.unlink(missing_ok=True)
                with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as listener:
                    listener.bind(str(self.path))
                    self.path.chmod(0o600)
                    listener.listen(1)
                    listener.settimeout(1)
                    while self.present() and not done.is_set():
                        try:
                            conn, _ = listener.accept()
                        except socket.timeout:
                            continue
                        with conn:
                            self.session(conn, done)
            except (ValueError, OSError, RuntimeError, RecursionError):
                done.wait(.4)
            finally:
                self.path.unlink(missing_ok=True)
