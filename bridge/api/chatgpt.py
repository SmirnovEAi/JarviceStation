"""Open-source Sign in with ChatGPT, one selected account per USB board."""

import base64
import hashlib
import hmac
import json
import secrets
import threading
import time
from urllib.parse import urlencode, parse_qs
from urllib.request import Request
from urllib.error import HTTPError

import jwt
from utils.egress import OPENAI, openai_json

ISSUER = "https://auth.openai.com"
API = "https://api.openai.com/v1"
TOKEN = ISSUER + "/api/accounts/oauth/token"
SCOPE = "chatgpt.tokens.use.direct"
DYNAMIC = "dynamic_agent_client"


def form(url, **values):
    return openai_json(
        url,
        method="POST",
        data=urlencode(values).encode(),
        headers={"Content-Type": "application/x-www-form-urlencoded"},
    )


def verify(identity, client, nonce):
    try:
        kid = jwt.get_unverified_header(identity).get("kid")
        keys = jwt.PyJWKSet.from_dict(openai_json(ISSUER + "/.well-known/jwks.json", timeout=6))
        candidates = [
            k.key for k in keys.keys if kid and k.key_id == kid and k.public_key_use in (None, "sig")
        ]
        if len(candidates) != 1:
            raise ValueError("Неизвестный ключ удостоверения OpenAI.")
        key = candidates[0]
        claims = jwt.decode(
            identity,
            key,
            algorithms=["RS256"],
            issuer=ISSUER,
            audience=client,
            options={"require": ["exp", "sub", "nonce", "iat"]},
        )
        if not hmac.compare_digest(claims["nonce"], nonce) or claims.get("azp", client) != client:
            raise ValueError("Неверная сессия входа.")
        return claims["sub"]
    except jwt.PyJWTError:
        raise ValueError("Не удалось проверить удостоверение OpenAI.") from None


def credentials(old, data):
    if data.get("token_type", "bearer").lower() != "bearer" or not data.get("access_token"):
        raise ValueError("OpenAI не выдал токен доступа.")
    scopes = data["scope"].split() if "scope" in data else old.get("scopes", [])
    if not {SCOPE, "resource.invoke"}.issubset(scopes):
        raise ValueError("Для этой учётной записи нет разрешения на запросы ChatGPT.")
    values = {k: data[k] for k in ("access_token", "refresh_token", "id_token") if data.get(k)}
    return old | values | {"scopes": scopes, "expires": time.time() + int(data["expires_in"])}


class ChatGPT:
    def __init__(self, vault):
        self.vault = vault
        self.lock = threading.RLock()
        self.pending = None
        self.session = vault.load()

    def connected(self):
        return bool(self.session.get("access_token"))

    def start(self, callback):
        with self.lock:
            state, nonce, verifier = (secrets.token_urlsafe(48) for _ in range(3))
            client = self.session.get("client_id", DYNAMIC)
            self.pending = (time.monotonic() + 300, state, nonce, verifier, callback, client)
            challenge = (
                base64.urlsafe_b64encode(hashlib.sha256(verifier.encode()).digest()).decode().rstrip("=")
            )
            args = dict(
                client_id=client,
                ext_agent_host_id=self.vault.host,
                response_type="code",
                redirect_uri=callback,
                state=state,
                nonce=nonce,
                resource=API,
                scope="openid profile email offline_access resource.invoke " + SCOPE,
                code_challenge_method="S256",
                code_challenge=challenge,
            )
            if client == DYNAMIC:
                args["agent_name_hint"] = "JarviceStation"
            return ISSUER + "/api/accounts/authorize?" + urlencode(args)

    def commit(self, record):
        self.vault.save(record)
        self.session = record

    def finish(self, query, callback):
        fields = parse_qs(query, keep_blank_values=True, max_num_fields=16)
        with self.lock:
            if not self.pending or any(len(v) != 1 for v in fields.values()):
                raise ValueError("Начните вход заново.")
            expires, state, nonce, verifier, redirect, expected = self.pending
            if (
                expires <= time.monotonic()
                or redirect != callback
                or not hmac.compare_digest(fields.get("state", [""])[0].encode(), state.encode())
            ):
                raise ValueError("Неверное или устаревшее состояние OAuth.")
            self.pending = None
            client = fields.get("client_id", [expected])[0]
            code = fields.get("code", [""])[0]
            if (
                "error" in fields
                or not code
                or not client
                or client == DYNAMIC
                or expected not in (DYNAMIC, client)
            ):
                raise ValueError("Вход не подтверждён.")
            if expected == DYNAMIC:
                self.commit({"client_id": client})
            data = form(
                TOKEN,
                grant_type="authorization_code",
                client_id=client,
                code=code,
                code_verifier=verifier,
                redirect_uri=redirect,
                resource=API,
            )
            subject = verify(data["id_token"], client, nonce)
            if self.session.get("subject", subject) != subject:
                raise ValueError("Выбран другой аккаунт.")
            self.commit(credentials({"client_id": client, "subject": subject}, data))

    def disconnect(self):
        with self.lock:
            self.pending = None
            old = self.session
            self.session = {k: old[k] for k in ("subject", "client_id") if k in old}
            revoked = False
            if old.get("refresh_token"):
                for delay in (0, 0.5):
                    try:
                        time.sleep(delay)
                        endpoint = openai_json(ISSUER + "/.well-known/openid-configuration")[
                            "revocation_endpoint"
                        ]
                        if not endpoint.startswith(ISSUER + "/"):
                            break
                        form(
                            endpoint,
                            client_id=old["client_id"],
                            token=old["refresh_token"],
                            token_type_hint="refresh_token",
                        )
                        revoked = True
                        break
                    except (OSError, KeyError, ValueError):
                        continue
            self.commit(self.session)
            return revoked

    def token(self):
        with self.lock:
            if not self.connected():
                raise ValueError("Войдите в ChatGPT через панель.")
            if self.session["expires"] < time.time() + 90:
                if not self.session.get("refresh_token"):
                    raise ValueError("Повторите вход в ChatGPT.")
                try:
                    data = form(
                        TOKEN,
                        grant_type="refresh_token",
                        client_id=self.session["client_id"],
                        refresh_token=self.session["refresh_token"],
                        resource=API,
                    )
                    self.commit(credentials(self.session, data))
                except HTTPError as exc:
                    if exc.code in (400, 401):
                        raise ValueError("Обновите вход в ChatGPT.") from None
                    raise
            return self.session["access_token"]

    def reply(self, prompt, model):
        headers = {"Authorization": "Bearer " + self.token(), "Content-Type": "application/json"}
        if not model:
            models = openai_json(API + "/models", headers=headers)["models"]
            model = next((x["slug"] for x in models if x.get("visibility") == "list"), None)
            if not model:
                raise ValueError("Нет доступной модели ChatGPT.")
        body = {
            "model": model,
            "input": [{"role": "user", "content": prompt}],
            "store": False,
            "stream": True,
        }
        req = Request(API + "/responses", data=json.dumps(body).encode(), headers=headers)
        with OPENAI.open(req, timeout=45) as stream:
            return stream_text(stream)


def stream_text(stream):
    chunks = []
    size = 0
    for line in stream:
        if not line.startswith(b"data:"):
            continue
        if line[5:].strip() == b"[DONE]":
            break
        event = json.loads(line[5:])
        if event["type"] == "response.output_text.delta":
            size += len(event["delta"])
            if size > 65536:
                raise ValueError("Ответ слишком большой.")
            chunks.append(event["delta"])
        if event["type"] == "response.completed" and chunks:
            return {"ok": True, "message": "".join(chunks)}
        if event["type"] in ("error", "response.failed", "response.incomplete"):
            break
    raise ValueError("ChatGPT не завершил текстовый ответ.")
