"""Send a short spoken command from the computer microphone or a WAV file."""
import argparse
import json
import os
import wave
from urllib.error import HTTPError, URLError
from urllib.request import Request, urlopen

RATE = 16000

def record(device):
    try:
        import sounddevice
    except ImportError as exc:
        raise ValueError("Установите sounddevice: python -m pip install sounddevice") from exc
    print("Говорите. Запись длится 3 секунды.", flush=True)
    with sounddevice.RawInputStream(samplerate=RATE, channels=1, dtype="int16", device=device) as mic:
        pcm, overflow = mic.read(RATE * 3)
    if overflow:
        raise ValueError("Переполнение буфера. Повторите запись.")
    return bytes(pcm)


def wav_pcm(path):
    with wave.open(path, "rb") as wav:
        if (wav.getnchannels(), wav.getsampwidth(), wav.getframerate()) != (1, 2, RATE):
            raise ValueError("Нужен WAV PCM 16 бит, моно, 16 кГц.")
        if not 0 < wav.getnframes() <= RATE * 4:
            raise ValueError("Длина записи должна быть от 1 сэмпла до 4 секунд.")
        return wav.readframes(wav.getnframes())


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    source = parser.add_mutually_exclusive_group(required=True)
    source.add_argument("--record", action="store_true")
    source.add_argument("--wav")
    parser.add_argument("--device")
    parser.add_argument("--bridge", default="http://127.0.0.1:8787")
    args = parser.parse_args()
    key = os.environ.get("SMARTBOARD_KEY", "")
    if not key:
        parser.error("Задайте SMARTBOARD_KEY в этом терминале.")
    try:
        selector = int(args.device) if args.device and args.device.isdecimal() else args.device
        pcm = record(selector) if args.record else wav_pcm(args.wav)
        request = Request(args.bridge.rstrip("/") + "/voice", data=pcm,
                          headers={"X-Board-Key": key, "Content-Type": "application/octet-stream"})
        with urlopen(request, timeout=120) as response:
            result = json.load(response)
        print(json.dumps(result, ensure_ascii=False, indent=2))
        return 0 if result.get("ok") else 1
    except HTTPError as exc:
        print(exc.read().decode("utf-8"))
        return 1
    except (ValueError, OSError, URLError, wave.Error) as exc:
        print(f"Ошибка: {exc}")
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
