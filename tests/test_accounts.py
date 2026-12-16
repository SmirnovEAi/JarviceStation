from pathlib import Path
import sys
import threading
import time
import unittest
from unittest.mock import patch
from tempfile import TemporaryDirectory
from urllib.parse import urlsplit, parse_qs, urlencode
import jwt
from cryptography.hazmat.primitives.asymmetric import rsa

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "bridge"))
from api import chatgpt as cg
from services.vault import Vault, StorageError


class FakeFlash:
    def __init__(self):
        self.lock = threading.RLock()
        self.current = None
        self.fail = False

    def request(self, operation, payload=b""):
        if operation == b"AUTHGET":
            return b"DATA " + self.current if self.current else b"EMPTY"
        if operation == b"AUTHPUT":
            self.stage = payload
            return b"OK"
        if operation == b"AUTHSTAGED":
            return b"DATA " + (b"bad" if self.fail else self.stage)
        if operation == b"AUTHCOMMIT":
            self.current = self.stage
            return b"OK"
        raise AssertionError(operation)


class Account(unittest.TestCase):
    callback = "http://127.0.0.1:8787/auth/callback"

    def setUp(self):
        tmp = TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.directory = Path(tmp.name)
        self.board = FakeFlash()
        self.vault = Vault(self.board, self.directory)
        self.session = cg.ChatGPT(self.vault)

    def test_atomic_encrypted_storage(self):
        self.vault.save({"token": "private-token"})
        self.assertNotIn(b"private-token", self.board.current)
        self.board.fail = True
        with self.assertRaises(StorageError):
            self.vault.save({"token": "should-not-save"})
        self.assertEqual(Vault(self.board, self.directory).load()["token"], "private-token")
        self.board.current = self.board.current[4:]
        with self.assertRaises(StorageError):
            self.vault.load()

    def test_login(self):
        params = parse_qs(urlsplit(self.session.start(self.callback)).query)
        self.assertEqual(params["code_challenge_method"], ["S256"])
        state = params["state"][0]
        key = rsa.generate_private_key(public_exponent=65537, key_size=2048)
        now = int(time.time())
        token = jwt.encode(
            {
                "iss": cg.ISSUER,
                "sub": "principal",
                "iat": now,
                "exp": now + 200,
                "aud": "issued",
                "nonce": params["nonce"][0],
            },
            key,
            algorithm="RS256",
            headers={"kid": "test-key"},
        )
        fields = urlencode(dict(code="test", state=state, client_id="issued"))
        with patch.object(cg, "openai_json") as keys, patch.object(cg, "form") as exchange:
            keys.return_value = {
                "keys": [
                    jwt.algorithms.RSAAlgorithm.to_jwk(key.public_key(), as_dict=True) | {"kid": "test-key"}
                ]
            }
            exchange.return_value = {
                "id_token": token,
                "access_token": "credential",
                "scope": "resource.invoke " + cg.SCOPE,
                "expires_in": 600,
            }
            with self.assertRaises(ValueError):
                self.session.finish("state=bad&code=x", self.callback)
            exchange.assert_not_called()
            self.session.finish(fields, self.callback)
            self.assertEqual(exchange.call_args.kwargs["client_id"], "issued")
            self.assertEqual(cg.ChatGPT(self.vault).token(), "credential")
            with self.assertRaises(ValueError):
                self.session.finish(fields, self.callback)
            with self.assertRaises(ValueError):
                cg.verify(token, "issued", "wrong-nonce")
            with self.assertRaises(ValueError):
                cg.verify(token, "different", params["nonce"][0])
            self.assertNotIn("credential", self.session.start(self.callback))
            self.session.disconnect()
            self.assertFalse(cg.ChatGPT(self.vault).connected())

    def test_missing_grant(self):
        with self.assertRaises(ValueError):
            cg.credentials({}, {"access_token": "x", "scope": "openid", "expires_in": 600})

    def test_refresh_rotates_once(self):
        self.session.commit(
            {
                "client_id": "id",
                "access_token": "old",
                "refresh_token": "refresh",
                "expires": 0,
                "scopes": [cg.SCOPE, "resource.invoke"],
            }
        )
        with patch.object(
            cg, "form", return_value={"access_token": "second", "refresh_token": "rotated", "expires_in": 600}
        ) as exchange:
            self.assertEqual(self.session.token(), "second")
            self.assertEqual(cg.ChatGPT(self.vault).token(), "second")
            self.assertEqual(self.vault.load()["refresh_token"], "rotated")
            exchange.assert_called_once()

    def test_stream(self):
        stream = [
            b'data: {"type":"response.output_text.delta","delta":"Hello"}\n',
            b'data: {"type":"response.output_text.delta","delta":" world"}\n',
            b'data: {"type":"response.completed"}\n',
        ]
        self.assertEqual(cg.stream_text(stream)["message"], "Hello world")
        with self.assertRaises(ValueError):
            cg.stream_text(stream[:-1])
