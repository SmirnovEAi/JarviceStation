import hashlib
import os
import re


def password_digest(password, salt):
    return hashlib.pbkdf2_hmac("sha256", password, salt, 310_000).hex()


def update_accounts(settings, data):
    accounts = settings.get("accounts", {}).copy()
    for role, change in data.items():
        if role not in ("admin", "operator") or not isinstance(change, dict):
            raise ValueError("Неизвестный уровень доступа.")
        login, password = change.get("login"), change.get("password")
        if not isinstance(login, str) or not re.fullmatch(r"[a-zA-Z0-9._-]{1,32}", login):
            raise ValueError("Укажите логин латиницей длиной до 32 символов.")
        if not isinstance(password, str) or not 12 <= len(password) <= 128:
            raise ValueError("Пароль должен содержать от 12 до 128 символов.")
        salt = os.urandom(16)
        accounts[role] = {
            "login": login,
            "salt": salt.hex(),
            "digest": password_digest(password.encode(), salt),
        }
    logins = [accounts.get(role, {}).get("login", role) for role in ("admin", "operator")]
    if len(set(logins)) != len(logins):
        raise ValueError("Логины администратора и оператора должны отличаться.")
    return settings | {"accounts": accounts}
