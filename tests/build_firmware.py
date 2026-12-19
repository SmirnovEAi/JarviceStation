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
        # Keep setup and all handlers reachable even with link-time optimisation.
        config = config.replace("REPLACE_WITH_LONG_RANDOM_KEY", "ci-only-board-fixture-123456")
        config = config.replace("REPLACE_WITH_DIFFERENT_PASSWORD", "ci-only-password")
        (dest / "secrets.h").write_text(config.replace("// #define PC_WOL_MAC", "#define PC_WOL_MAC"))
        vpn = (dest / "vpn.example.h").read_text()
        for token in ("REPLACE_WITH_BOARD_PRIVATE_KEY", "REPLACE_WITH_PEER_PUBLIC_KEY"):
            vpn = vpn.replace(token, "A" * 43 + "=")
        (dest / "vpn.h").write_text(vpn)
        if profile in ("c3-station", "bt-sender"):
            source = ROOT / "ESP32Station"
            root = root / source.name
            root.mkdir()
            shutil.copy(source / "platformio.ini", root)
            shutil.copy(source / "pack_page.py", root)
            shutil.copy(source / "station.csv", root)
            for directory in ("src", "include"):
                target = root / directory
                target.mkdir()
                for path in (source / directory).iterdir():
                    if path.suffix in (".cpp", ".h") and path.name not in ("secrets.h", "vpn.h", "lan_private.h"):
                        shutil.copy(path, target)
            (root / "include/lan_private.h").write_text(
                'const char lanCert[]="ci", lanKey[]="ci"; const uint8_t audioKey[32]={0};\n'
            )
            fixture = (root / "include/secrets.example.h").read_text()
            fixture = fixture.replace("REPLACE_WITH_LONG_RANDOM_KEY", "ci-only-board-fixture-123456")
            fixture = fixture.replace("REPLACE_WITH_DIFFERENT_PASSWORD", "ci-only-password")
            fixture = fixture.replace("REPLACE_WITH_AP_PASSWORD", "ci-only-ap-password")
            (root / "include/secrets.h").write_text(fixture)
        subprocess.run(
            [sys.executable, "-m", "platformio", "run", "-e", profile, "-j", "3"], cwd=root, check=True
        )

        if profile == "c3-station":
            test = root / "alice_api_test"
            json = root / ".pio/libdeps/c3-station/ArduinoJson/src"
            subprocess.run(["c++", "-std=c++11", "-I", str(json), "-I", str(root / "include"),
                            str(ROOT / "tests/alice_api.cpp"), "-o", str(test)], check=True)
            subprocess.run([str(test)], check=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("profile", choices=["c3", "c3-vpn", "c3-station", "bt-sender"])
    build(parser.parse_args().profile)
