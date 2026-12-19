"""Authenticated one-time unlock on the user's own C3. Never fetch or log its OAuth record."""
import argparse
import base64
import json
import os
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "bridge"))
from board_storage import BoardStorage


def migrate(board, path):
    if path.is_symlink() or not path.is_file() or path.stat().st_mode & 0o077:
        raise ValueError("Для переноса нужен закрытый host.json существующей установки.")
    key = bytes.fromhex(json.loads(path.read_text())["key"])
    if len(key) != 32:
        raise ValueError("Некорректная длина ключа.")
    if board.request(b"STATION", base64.b64encode(bytes([0xA5]) + key)) != b"OK":
        raise RuntimeError("Плата не подтвердила перенос. Проверьте предыдущий вход и настройки.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--port", required=True)
    parser.add_argument("--vault", type=Path, default=Path.home() / ".jarvice/host.json")
    args = parser.parse_args()
    connection = BoardStorage(args.port, os.environ["SMARTBOARD_KEY"].encode())
    try:
        migrate(connection, args.vault)
        print("Плата подтвердила перенос. Проверьте доступ к моделям отдельно.")
    finally:
        connection.close()
