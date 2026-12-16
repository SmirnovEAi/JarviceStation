import os

PUBLIC_ENV = (
    "SMARTBOARD_API_ORIGINS",
    "SMARTBOARD_E5_MODEL",
    "SMARTBOARD_VOSK_MODEL",
    "SMARTBOARD_VOSK_SPEAKER_MODEL",
    "OPENAI_MODEL",
    "ANTHROPIC_MODEL",
    "YANDEX_TV_ID",
    "SBER_TV_ENTITY",
    "SPOTIFY_CLIENT_ID",
)
PRIVATE_ENV = (
    "SMARTBOARD_YANDEX_HOME_TOKEN",
    "OPENAI_API_KEY",
    "ANTHROPIC_API_KEY",
    "SPOTIFY_ACCESS_TOKEN",
    "SPOTIFY_REFRESH_TOKEN",
    "HA_TOKEN",
    "YOUTUBE_API_KEY",
)


def setting_value(settings, name, default=""):
    return os.environ.get(name) or settings.get("environment", {}).get(name) or default
