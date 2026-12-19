"""Audio-only LAN/USB peripheral. No transcription, command parsing, web server or service keys."""
import argparse
from array import array
import base64
from collections import deque
import hashlib
import json
import os
from pathlib import Path
import secrets
import socket
import struct
import subprocess
from time import monotonic, sleep, time_ns

from cryptography.exceptions import InvalidTag
from cryptography.hazmat.primitives.ciphers.aead import AESGCM

PORT = 37951


def encode(cipher, challenge, payload):
    iv = os.urandom(12)
    return iv + cipher.encrypt(iv, payload, challenge)


def decode(cipher, challenge, packet):
    if len(packet) < 29:
        raise InvalidTag
    return cipher.decrypt(packet[:12], packet[12:], challenge)


def inventory(devices, paired, allow_input):
    result = {}
    counts = {}
    for item in devices:
        for kind, key in (("i", "input"), ("o", "output")):
            if not item["max_" + key + "_channels"] or (kind == "i" and not allow_input):
                continue
            name = item["name"]
            token = kind + "-" + name
            counts[token] = counts.get(token, 0) + 1
            ordinal = counts[token]
            uid = hashlib.sha256((token + str(ordinal)).encode()).hexdigest()[:10]
            title = name if ordinal == 1 else f"{name} ({ordinal})"
            result[uid] = (title[:32], kind, item["index"])
    for device in paired:
        result[device["id"]] = (device["name"][:32], "c" if device["connected"] else "b", None)
    return dict(list(result.items())[:8])


class Clip:
    """Energy gate with short pre-roll. Only the board asks for audio by clip number."""
    def __init__(self):
        self.pre = deque(maxlen=5)
        self.started = self.number = self.quiet = self.loud = 0
        self.data = bytearray()
        self.ready = False

    def feed(self, pcm, now):
        if self.number and now - self.started > 18:
            self.__init__()
        if self.ready:
            return
        samples = array("h", pcm)
        loud = sum(x*x for x in samples) > 390**2 * len(samples)
        if not self.number:
            self.pre.append(pcm)
            if not loud:
                return
            self.number = secrets.randbits(32) or 1
            self.started = now
            self.data.extend(b"".join(self.pre))
        else:
            self.data.extend(pcm)
        if loud:
            self.loud += len(pcm)
            self.quiet = 0
        else:
            self.quiet += len(pcm)
        if self.quiet >= 10400 or len(self.data) >= 159000:
            if self.loud < 2400:
                self.__init__()
            else:
                self.ready = True
                del self.data[160000:]


class Audio:
    def __init__(self, config, helper):
        import sounddevice as sd
        self.sd = sd
        self.helper = helper
        self.allow = config.get("allow_input", False)
        self.streams, self.clips, self.buffers = {}, {}, {}
        self.note = ""
        self.devices = {}
        self.paired = []
        self.paused = False
        self.next_scan = 0
        self.pending = None
        self.ack = ""
        self.last_frame = None
        self.signal = {}
        self.denied = set()
        self.frames = self.played = 0
        self.rescan()

    def rescan(self):
        self.next_scan = monotonic() + 8
        peers = []
        if self.helper.is_file():
            try:
                peers = json.loads(subprocess.check_output([self.helper], timeout=3, stderr=subprocess.DEVNULL))
                if self.note == "Нет доступа к Bluetooth":
                    self.note = ""
            except (OSError, ValueError, subprocess.SubprocessError):
                self.note = "Нет доступа к Bluetooth"
                peers = self.paired
        if peers != self.paired or not self.streams:
            self.select([])
            self.sd._terminate()
            self.sd._initialize()
        self.paired = peers
        self.devices = inventory(self.sd.query_devices(), peers, self.allow)

    def connect(self, uid):
        if self.pending or uid == self.ack or self.devices.get(uid, ("", ""))[1] != "b":
            return
        self.pending = (uid, subprocess.Popen([self.helper, uid], stdout=subprocess.DEVNULL,
                                              stderr=subprocess.DEVNULL), monotonic())
        self.note = "Запрашиваю Bluetooth"

    def tick(self):
        if self.pending:
            uid, task, started = self.pending
            if task.poll() is not None or monotonic() - started > 14:
                if task.poll() is None:
                    task.terminate()
                self.ack = uid
                self.note = "Проверяю аудиовыход" if task.returncode == 0 else "Не удалось подключить Bluetooth"
                self.pending = None
                self.next_scan = monotonic() + 1
        if monotonic() > self.next_scan and not self.pending:
            self.rescan()

    def open(self, uid):
        _, kind, index = self.devices[uid]
        if kind == "o":
            buf = self.buffers[uid] = bytearray()
            def output(out, frames, timing, status):
                count = min(len(buf), frames * 2)
                out[:] = bytes(buf[:count]) + bytes(frames * 2 - count)
                del buf[:count]
                self.played += count
            stream = self.sd.RawOutputStream(device=index, channels=1, samplerate=22050,
                                              dtype="int16", callback=output, latency="high")
        elif kind == "i" and self.allow:
            self.signal[uid] = monotonic()
            def capture(data, frames, timing, status):
                now = monotonic()
                pcm = bytes(data)
                if pcm.strip(b"\0"):
                    self.signal[uid] = now
                if not self.paused and uid in self.clips:
                    self.clips[uid].feed(pcm, now)
            self.clips[uid] = Clip()
            stream = self.sd.RawInputStream(device=index, channels=1, samplerate=8000,
                                             blocksize=400, dtype="int16", callback=capture)
        else:
            return
        try:
            stream.start()
        except Exception:
            stream.close()
            raise
        self.streams[uid] = stream
        self.denied.discard(uid)

    def select(self, use):
        self.denied.intersection_update(use)
        for uid in list(self.streams):
            if uid not in use or uid not in self.devices or not self.streams[uid].active:
                self.streams.pop(uid).close()
                self.clips.pop(uid, None)
                self.buffers.pop(uid, None)
        for uid in use:
            if uid not in self.devices or uid in self.streams:
                continue
            try:
                self.open(uid)
                self.note = ""
            except (self.sd.PortAudioError, ValueError):
                self.clips.pop(uid, None)
                self.buffers.pop(uid, None)
                if self.devices[uid][1] == "i":
                    self.denied.add(uid)
                self.note = "Нет доступа к аудиоустройству"

    def playback(self, data):
        if len(data) < 7 or len(data) % 2 == 0:
            return
        frame, = struct.unpack_from("<I", data, 1)
        if self.last_frame is not None and (frame - self.last_frame - 1) % 2**32 > 2**31:
            return
        self.last_frame = frame
        self.frames += 1
        for buf in self.buffers.values():
            if len(buf) > 18000:
                del buf[:-8000]
            buf.extend(data[5:])

    def control(self, r):
        self.paused = bool(r.get("pause"))
        for uid, clip in self.clips.items():
            if clip.number in r.get("discard", []):
                self.clips[uid] = Clip()
        if self.paused:
            for uid in self.clips:
                self.clips[uid] = Clip()
        if r.get("connect"):
            self.connect(r["connect"])
        elif not self.pending:
            self.ack = ""
        self.select(r.get("use", []))

    def report(self, last, now, block=840):
        r = dict(listening=bool(self.clips), hearing=any(c.number for c in self.clips.values()),
                 inputError=bool(getattr(self, "denied", None)) or
                 any(now - getattr(self, "signal", {}).get(uid, now) > 4 for uid in self.clips))
        mic = last.get("mic")
        clip = self.clips.get(mic)
        if clip and clip.ready and last.get("take") == clip.number:
            pos = last.get("offset", 0)
            if 0 <= pos < len(clip.data):
                r.update(clip=clip.number, offset=pos,
                         data=base64.b64encode(clip.data[pos:pos + block]).decode())
                return r
        r["dev"] = [[uid, title, kind] for uid, (title, kind, _) in self.devices.items()]
        r["voice"] = [[uid, c.number, max(0, int((now-c.started)*1000)), len(c.data) if c.ready else 0]
                      for uid, c in self.clips.items() if c.number]
        r.update(ack=self.ack, note=self.note, frames=self.frames, played=self.played)
        return r


def packet_bytes(data):
    return json.dumps(data, ensure_ascii=False, separators=(",", ":")).encode()


def serve_usb(config, audio, path):
    """The local socket is created only by the USB panel in a private directory."""
    info = path.parent.stat()
    if info.st_uid != os.getuid() or info.st_mode & 0o077:
        raise OSError("Private audio directory required")
    with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as channel:
        channel.settimeout(5)
        channel.connect(str(path))
        audio.last_frame = None
        last = {}
        frame = 0
        with channel.makefile("rb") as incoming:
            while True:
                audio.tick()
                msg = audio.report(last, monotonic(), block=1800)
                msg.update(id=config["id"], name=config["name"][:20])
                channel.sendall(packet_bytes(msg) + b"\n")
                raw = incoming.readline(15000)
                if not raw.endswith(b"\n"):
                    return
                last = json.loads(raw)
                if not last.get("ok"):
                    return
                audio.control(last)
                if last.get("pcm"):
                    data = base64.b64decode(last["pcm"], validate=True)
                    audio.playback(b"P" + struct.pack("<I", frame) + data)
                    frame = (frame + 1) % 2**32
                if not last.get("take") and not last.get("pcm"):
                    sleep(.065 if audio.buffers or audio.clips else .6)


def serve(config, audio, addr, cable=None):
    cipher = AESGCM(bytes.fromhex(config["key"]))
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
        s.settimeout(1.2)
        s.connect((addr, PORT))
        s.send(b"JARVICE?")
        challenge = s.recv(40)
        if len(challenge) != 8:
            return
        audio.last_frame = None
        next_send, last_reply, last = 0, monotonic(), {}
        pending = deque(maxlen=12)
        s.settimeout(0.03)
        while monotonic() - last_reply < 5:
            if cable and cable.exists():
                return
            audio.tick()
            now = monotonic()
            if now >= next_send:
                req = audio.report(last, now)
                req.update(type="node", id=config["id"], seq=time_ns()//1000, name=config["name"][:20])
                while len(packet_bytes(req)) > 1380 and req.get("dev"):
                    req["dev"].pop()
                pending.append(req["seq"])
                s.send(encode(cipher, challenge, packet_bytes(req)))
                next_send = now + (0.09 if last.get("take") else 0.2 if audio.clips else 0.8)
            try:
                data = decode(cipher, challenge + b"\x01", s.recv(1750))
            except (InvalidTag, socket.timeout):
                continue
            if data.startswith(b"P"):
                audio.playback(data)
            elif data.startswith(b"{"):
                msg = json.loads(data)
                if not msg.get("ok") or msg.get("seq") not in pending:
                    continue
                while pending and pending[0] <= msg["seq"]:
                    pending.popleft()
                last_reply = monotonic()
                last = msg
                audio.control(last)
                if last.get("take"):
                    next_send = 0


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("config", type=Path)
    args = parser.parse_args()
    config = json.loads(args.config.read_text())
    audio = Audio(config, args.config.parent / "paired")
    cable = args.config.parent / "audio.sock"
    while True:
        if cable.exists() and hasattr(socket, "AF_UNIX"):
            try:
                serve_usb(config, audio, cable)
            except (OSError, ValueError):
                pass
            finally:
                audio.select([])
            sleep(.25)
        for host in (config["host"], config["fallback"]):
            if cable.exists() and hasattr(socket, "AF_UNIX"):
                # Probe stale sockets without losing Wi-Fi failover.
                try:
                    with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as probe:
                        probe.settimeout(.3)
                        probe.connect(str(cable))
                    break
                except OSError:
                    pass
            try:
                serve(config, audio, host, cable if not cable.exists() else None)
            except (OSError, ValueError):
                pass
            finally:
                audio.select([])
            sleep(1)


if __name__ == "__main__":
    main()
