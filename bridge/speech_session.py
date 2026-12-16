"""Ephemeral caller verification for the dashboard microphone."""
from functools import lru_cache
import json
from math import sqrt
import os
from pathlib import Path
import threading
import time

from commands import words
from schemas.command import parse, Command

RATE = 16000
SESSION_SECONDS = 12
MIN_FRAMES = 30
SPEAKER_SIMILARITY = 0.65
SHORT_VECTOR_FLOOR = 0.30
SHORT_VECTOR_SIMILARITY = 0.46
MAX_PITCH_RATIO = 1.32
MAX_SINGLE_SPEAKER_PAUSE = 0.35
ROOT = Path(__file__).parent
LOCK = threading.Lock()
WAKE = {}


@lru_cache(maxsize=4)
def model(path, speaker=False):
    from vosk import Model, SpkModel

    if not Path(path).is_dir():
        raise ValueError(f"Модель Vosk не найдена: {'голос говорящего' if speaker else 'русская речь'}.")
    return (SpkModel if speaker else Model)(path)


def recognize(pcm, settings, speaker=False):
    from vosk import KaldiRecognizer

    config = settings.get("environment", {})
    path = os.environ.get("SMARTBOARD_VOSK_MODEL") or config.get("SMARTBOARD_VOSK_MODEL") or str(ROOT / "model-ru")
    rec = KaldiRecognizer(model(path), RATE)
    rec.SetWords(True)
    if speaker:
        path = (os.environ.get("SMARTBOARD_VOSK_SPEAKER_MODEL") or config.get("SMARTBOARD_VOSK_SPEAKER_MODEL")
                or str(ROOT / "model-spk"))
        rec.SetSpkModel(model(path, True))
    chunks = []
    for offset in range(0, len(pcm), 4096):
        if rec.AcceptWaveform(pcm[offset:offset + 4096]):
            chunks.append(json.loads(rec.Result()))
    chunks.append(json.loads(rec.FinalResult()))
    return chunks


def speaker_vector(pcm, settings):
    matches = [item for item in recognize(pcm, settings, speaker=True)
               if item.get("spk") and item.get("spk_frames", 0) >= MIN_FRAMES]
    if not matches:
        return None
    return max(matches, key=lambda item: item["spk_frames"])["spk"]


def cosine_similarity(left, right):
    if not left or not right or len(left) != len(right):
        return -1.0
    magnitude = sqrt(sum(x * x for x in left) * sum(y * y for y in right))
    return sum(x * y for x, y in zip(left, right)) / magnitude if magnitude else -1.0


def voiced_pitch(pcm):
    import numpy as np

    samples = np.frombuffer(pcm, dtype="<i2").astype(np.float32)
    window = 640
    lags = np.arange(40, 220)
    estimates = []
    for offset in range(0, len(samples) - window + 1, 320):
        frame = samples[offset:offset + window]
        frame = frame - frame.mean()
        energy = np.dot(frame, frame)
        if energy < window * 150**2:
            continue
        correlation = np.correlate(frame, frame, mode="full")[window - 1:]
        prefix = np.concatenate(([0], np.cumsum(frame * frame, dtype=np.float64)))
        norm = np.sqrt(prefix[window - lags] * (prefix[-1] - prefix[lags]))
        normalized = correlation[lags] / np.maximum(norm, 1)
        peaks = np.flatnonzero((normalized[1:-1] >= 0.68)
                               & (normalized[1:-1] >= normalized[:-2])
                               & (normalized[1:-1] >= normalized[2:]))
        if peaks.size:
            estimates.append(RATE / lags[peaks[0] + 1])
    return float(np.median(estimates)) if len(estimates) >= 5 else None


def short_signature(pcm, pitch, settings):
    # Repeat only the same clipped utterance to reduce edge effects in Vosk's pooling.
    # The repeated vector is used only alongside evidence from the original recording.
    repeated = (pcm * 3)[:RATE * 2 * 6]
    return speaker_vector(repeated, settings), pitch


def same_speaker(reference, candidate, candidate_pcm, settings):
    score = cosine_similarity(reference[0], candidate)
    if score >= SPEAKER_SIMILARITY:
        return True
    if score < SHORT_VECTOR_FLOOR:
        return False
    repeated, pitch = reference[1]
    candidate_pitch = voiced_pitch(candidate_pcm)
    if not pitch or not candidate_pitch or max(pitch, candidate_pitch) > MAX_PITCH_RATIO * min(pitch, candidate_pitch):
        return False
    return cosine_similarity(repeated, short_signature(candidate_pcm, candidate_pitch, settings)[0]) >= SHORT_VECTOR_SIMILARITY


def one_utterance(results, wake_word_count):
    phrases = [part.get("result", []) for part in results if part.get("text")]
    if len(phrases) != 1 or len(phrases[0]) <= wake_word_count:
        return False
    phrase = phrases[0]
    return all(phrase[i]["start"] - phrase[i - 1]["end"] <= MAX_SINGLE_SPEAKER_PAUSE
               for i in range(wake_word_count, len(phrase)))


def microphone_command(session, pcm, settings, final, is_immediate):
    """Return a command only after a wake phrase and a matching speaker sample."""
    name = settings["assistant_name"]
    results = recognize(pcm, settings)
    text = " ".join(item["text"] for item in results if item.get("text"))
    if not text:
        return None, "Слушаю." if not final else "Речь не распознана."
    parsed = parse(text, name)
    tail = parsed.tail if parsed else None
    wake = parsed.wake if parsed else name
    now = time.monotonic()
    with LOCK:
        for key in list(WAKE):
            if WAKE[key][0] <= now:
                del WAKE[key]
        anchor = WAKE.get(session)
    if tail == "":
        if not final:
            return None, f"Услышал «{name}»."
        identity = speaker_vector(pcm, settings)
        if not identity:
            return None, f"Скажите «{name}» отчётливее, чтобы определить говорящего."
        signature = (identity, short_signature(pcm, voiced_pitch(pcm), settings))
        with LOCK:
            if len(WAKE) >= 24 and session not in WAKE:
                return None, "Слишком много открытых голосовых сеансов."
            WAKE[session] = (time.monotonic() + SESSION_SECONDS, signature, name, parsed.route)
        return None, "Слушаю вашу команду."
    command = tail if tail is not None else text
    route = parsed.route if parsed else (anchor[3] if anchor else "general")
    if not final and (route != "general" or not is_immediate(command)):
        return None, "Слушаю."
    # In a room explicitly set up for one speaker, the wake word and command can
    # share an utterance. This never grants a speaker lock across separate turns.
    if (tail and settings.get("speaker_mode") == "one_speaker"
            and one_utterance(results, len(words(wake)))):
        with LOCK:
            WAKE.pop(session, None)
        return Command(route, command, wake), ""
    if tail is not None:
        timed_words = [word for item in results for word in item.get("result", [])]
        index = len(words(wake)) - 1
        if index + 1 >= len(timed_words):
            return None, "Не удалось отделить имя ассистента от команды."
        end = timed_words[index]["end"]
        start = timed_words[index + 1]["start"]
        split = round((end + max(end, start)) * RATE / 2) * 2
        reference_pcm, caller_pcm = pcm[:split], pcm[split:]
        identity = speaker_vector(reference_pcm, settings)
        caller = speaker_vector(caller_pcm, settings)
        score = cosine_similarity(identity, caller)
        short = (None, None)
        if SHORT_VECTOR_FLOOR <= score < SPEAKER_SIMILARITY:
            short = short_signature(reference_pcm, voiced_pitch(reference_pcm), settings)
        reference = (identity, short)
    elif anchor and anchor[2] == name:
        reference, caller_pcm = anchor[1], pcm
        caller = speaker_vector(caller_pcm, settings)
    else:
        return None, f"Начните с имени «{name}»."
    if not same_speaker(reference, caller, caller_pcm, settings):
        return None, (f"Не удалось сопоставить голос. Повторите «{name}» и команду одним голосом, без длинной паузы."
                      if final else "Проверяю говорящего.")
    with LOCK:
        if tail is None and (WAKE.get(session) is not anchor or anchor[0] <= time.monotonic()):
            return None, f"Скажите «{name}» снова."
        WAKE.pop(session, None)
    return Command(route, command, wake), ""
