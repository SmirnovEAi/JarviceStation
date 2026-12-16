"""Build the tracked firmware in isolation, excluding all real deployment files."""
import argparse
from pathlib import Path
import tempfile
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
SKETCH = "ESP32C3AudioBridge"


def build(profile):
    with tempfile.TemporaryDirectory() as path:
        root = Path(path)
        shutil.copy(ROOT / "platformio.ini", root)
        dest = root / SKETCH
        dest.mkdir()
        for name in (SKETCH + ".ino", "ui.h", "network.h", "storage.h", "secrets.example.h", "vpn.example.h"):
            shutil.copy(ROOT / SKETCH / name, dest)
        config = (dest / "secrets.example.h").read_text()
        (dest / "secrets.h").write_text(config.replace("// #define PC_WOL_MAC", "#define PC_WOL_MAC"))
        shutil.copy(dest / "vpn.example.h", dest / "vpn.h")
        subprocess.run([sys.executable, "-m", "platformio", "run", "-e", profile, "-j", "3"],
                       cwd=root, check=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("profile", choices=["c3", "c3-vpn"])
    build(parser.parse_args().profile)
