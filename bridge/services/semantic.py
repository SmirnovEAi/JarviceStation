"""Start one background loader per model. Never queue a command for later execution."""
from functools import lru_cache
import logging
from pathlib import Path
import threading
import time

DEFAULT_MODEL = "intfloat/multilingual-e5-small"
RETRY_SECONDS = 60


class ModelUnavailable(Exception):
    def __init__(self, state):
        self.state = state
        super().__init__(
            "Команда не выполнена. Введите точную фразу или повторите после загрузки поиска по смыслу."
            if state == "loading" else
            "Поиск по смыслу недоступен. Проверьте модель и зависимости. Точные команды работают."
        )


def load_encoder(source):
    from sentence_transformers import SentenceTransformer
    model = SentenceTransformer(source, device="cpu", local_files_only=Path(source).is_dir())
    # Exercise the first inference in the worker, without passing it any user input.
    model.encode(["query: проверка связи"], normalize_embeddings=True)
    return model


def encode(model, phrases):
    return model.encode(["query: " + p for p in phrases], normalize_embeddings=True)


class SemanticSearch:
    def __init__(self, source=DEFAULT_MODEL):
        self.source = source
        self._lock = threading.Lock()
        self._state = "idle"
        self._retry_at = 0
        self._model = None
        self._phrases = None

    @property
    def state(self):
        with self._lock:
            return self._state

    def start(self):
        with self._lock:
            if self._state in ("loading", "ready") or time.monotonic() < self._retry_at:
                return
            self._state = "loading"
            threading.Thread(target=self._load, name="semantic-loader", daemon=True).start()

    def _load(self):
        try:
            model = load_encoder(self.source)
        except Exception as exc:
            logging.warning("Semantic model unavailable (%s)", type(exc).__name__)
            with self._lock:
                self._retry_at = time.monotonic() + RETRY_SECONDS
                self._state = "error"
            return
        with self._lock:
            self._model = model
            # Scope cached vectors to one encoder, without retaining the previous search.
            self._phrases = lru_cache(maxsize=8)(lambda phrases: encode(model, phrases))
            self._state = "ready"

    def match(self, text, actions):
        candidates = [(index, p) for index, action in enumerate(actions) for p in action["phrases"]]
        if not candidates:
            return None, 0.0
        for index, phrase in candidates:
            if text.casefold() == phrase.casefold():
                return index, 100.0

        self.start()
        state = self.state
        if state != "ready":
            raise ModelUnavailable(state)
        vector = encode(self._model, [text])[0]
        vectors = self._phrases(tuple(p for _, p in candidates))
        scores = {}
        for (index, _), score in zip(candidates, vectors @ vector):
            scores[index] = max(scores.get(index, -1), float(score))
        ranked = sorted(scores.items(), key=lambda pair: pair[1], reverse=True)
        index, best = ranked[0]
        ambiguous = len(ranked) > 1 and best - ranked[1][1] < 0.02
        return (None if ambiguous else index), max(0.0, min(100.0, best * 100))
