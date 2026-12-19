"""Authenticated encrypted settings persisted by the ESP over USB."""
import base64
import binascii
import json
import os
import threading
import time

from cryptography.exceptions import InvalidTag
from cryptography.hazmat.primitives import hashes
from cryptography.hazmat.primitives.ciphers.aead import AESGCM
from cryptography.hazmat.primitives.kdf.hkdf import HKDF
from serial import Serial, SerialException

try:
    from termios import error as PortSettingsError
except ImportError:
    PortSettingsError = OSError

LIMIT = 12288
AUTH_LIMIT = 24576
CONTEXT = b"SmartBoard USB configuration v1"


class StorageError(RuntimeError):
    """The board did not confirm storage or returned an invalid record."""


class BoardStorage:
    def __init__(self, path, board_key):
        if not board_key or any(byte <= 32 or byte >= 127 for byte in board_key):
            raise StorageError("Для USB требуется ключ платы без пробелов.")
        self.key = board_key
        self.lock = threading.RLock()
        self.aead = AESGCM(HKDF(algorithm=hashes.SHA256(), length=32, salt=None,
                                info=CONTEXT).derive(board_key))
        self.port = Serial(baudrate=115200, timeout=0.25, write_timeout=4, exclusive=True)
        self.port.port = path
        self.port.dtr = False
        self.port.rts = False

    def close(self):
        with self.lock:
            self.port.close()

    def request(self, operation, payload=b"", *, station_audio=False):
        line = b"\nCFG " + operation + b" " + self.key + (b" " + payload if payload else b"") + b"\n"
        with self.lock:
            try:
                if not self.port.is_open:
                    self.port.open()
                    # The USB driver can pulse reset at open. Let the firmware start.
                    time.sleep(2)
                self.port.reset_input_buffer()
                if station_audio and operation == b"STATION" and len(line) <= 4096:
                    # Only C3 station USB audio has the larger native CDC receive queue.
                    self.port.write(line)
                elif payload:
                    for offset in range(0, len(line), 64):
                        self.port.write(line[offset:offset + 64])
                        self.port.flush()
                        time.sleep(0.008)
                else:
                    self.port.write(line)
                self.port.flush()
                deadline = time.monotonic() + (30 if operation == b"INIT" else 5)
                pending = bytearray()
                while time.monotonic() < deadline:
                    if station_audio:
                        pending.extend(self.port.read(max(1, min(8192, self.port.in_waiting))))
                    else:
                        pending.extend(self.port.read_until(b"\n", AUTH_LIMIT + 32))
                    if len(pending) > AUTH_LIMIT + 32:
                        raise StorageError("Плата вернула слишком длинный ответ.")
                    if pending.endswith(b"\n"):
                        response = bytes(pending).rstrip(b"\r\n")
                        pending.clear()
                        if response.startswith(b"CFG "):
                            return response[4:]
            except (OSError, SerialException, PortSettingsError):
                self.port.close()
                raise StorageError("USB-порт ESP недоступен. Проверьте подключение платы.") from None
        raise StorageError("ESP не подтвердила запрос к памяти по USB.")

    def encode(self, settings):
        nonce = os.urandom(12)
        plain = json.dumps(settings, ensure_ascii=False, separators=(",", ":")).encode()
        record = base64.b64encode(nonce + self.aead.encrypt(nonce, plain, CONTEXT))
        if len(record) > LIMIT:
            raise StorageError("Настройки не помещаются в запись ESP. Удалите лишние команды.")
        return record

    def decode(self, record):
        try:
            blob = base64.b64decode(record, validate=True)
            plain = self.aead.decrypt(blob[:12], blob[12:], CONTEXT)
            data = json.loads(plain)
        except (InvalidTag, binascii.Error, UnicodeError, ValueError):
            raise StorageError("Запись ESP повреждена или зашифрована другим ключом.") from None
        if not isinstance(data, dict):
            raise StorageError("Неверный формат записи ESP.")
        return data

    def load(self):
        response = self.request(b"GET")
        if response == b"EMPTY":
            return None
        if response.startswith(b"DATA "):
            return self.decode(response[5:])
        raise StorageError("Хранилище ESP не открылось. Проверьте инициализацию LittleFS.")

    def save(self, data):
        record = self.encode(data)
        with self.lock:
            for _ in range(3):
                if self.request(b"PUT", record) == b"OK" and self.request(b"STAGED") == b"DATA " + record:
                    break
            else:
                raise StorageError("Промежуточная запись в ESP не прошла сверку.")
            if self.request(b"COMMIT") != b"OK" or self.request(b"GET") != b"DATA " + record:
                raise StorageError("ESP не подтвердила окончательное сохранение.")
