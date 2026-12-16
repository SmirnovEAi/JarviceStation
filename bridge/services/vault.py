"""Encrypt the OAuth record with a key that never travels to the ESP."""

import base64
import json
import os
from pathlib import Path
import uuid

from cryptography.hazmat.primitives.ciphers.aead import AESGCM
from cryptography.exceptions import InvalidTag
from board_storage import StorageError, AUTH_LIMIT

CONTEXT = b"JarviceStation/C3/oauth/v1"


class Vault:
    def __init__(self, board, directory=None):
        directory = directory or Path.home() / ".jarvice"
        directory.mkdir(mode=0o700, parents=True, exist_ok=True)
        path = directory / "host.json"
        if not path.exists():
            with os.fdopen(os.open(path, os.O_CREAT | os.O_EXCL | os.O_WRONLY, 0o600), "w") as file:
                json.dump({"host": uuid.uuid4().urn, "key": os.urandom(32).hex()}, file)
        if os.name == "posix" and path.stat().st_mode & 0o077:
            raise StorageError("Закройте доступ других пользователей к host.json (chmod 600).")
        host = json.loads(path.read_text())
        self.host = host["host"]
        self.cipher = AESGCM(bytes.fromhex(host["key"]))
        self.board = board

    def load(self):
        raw = self.board.request(b"AUTHGET")
        if raw == b"EMPTY":
            return {}
        if not raw.startswith(b"DATA "):
            raise StorageError("Нужна прошивка C3 с хранилищем OAuth и инициализированная LittleFS.")
        try:
            blob = base64.b64decode(raw[5:], validate=True)
            return json.loads(self.cipher.decrypt(blob[:12], blob[12:], CONTEXT))
        except (ValueError, InvalidTag):
            raise StorageError("Не удалось проверить запись OAuth. Проверьте ключ моста.") from None

    def save(self, data):
        nonce = os.urandom(12)
        plain = json.dumps(data, separators=(",", ":")).encode()
        record = base64.b64encode(nonce + self.cipher.encrypt(nonce, plain, CONTEXT))
        if len(record) > AUTH_LIMIT:
            raise StorageError("Запись OAuth не помещается на плату.")
        with self.board.lock:
            if (
                self.board.request(b"AUTHPUT", record) != b"OK"
                or self.board.request(b"AUTHSTAGED") != b"DATA " + record
                or self.board.request(b"AUTHCOMMIT") != b"OK"
                or self.load() != data
            ):
                raise StorageError("Плата не подтвердила запись OAuth.")
