import os
from urllib.parse import urlsplit


def music_source(client, track_id):
    options = client.tracks_download_info(track_id)
    available = [item for item in (options or []) if item.codec == "mp3" and item.preview is False]
    if not available:
        return None
    selected = max(available, key=lambda item: item.bitrate_in_kbps or 0)
    source = selected.get_direct_link()
    parsed = urlsplit(source)
    if (
        parsed.scheme != "https"
        or not (parsed.hostname or "").endswith(".yandex.net")
        or parsed.username is not None
        or parsed.password is not None
    ):
        return None
    return source


def music_token(settings):
    return os.environ.get("SMARTBOARD_YANDEX_MUSIC_TOKEN", "").strip() or settings["access_token"]


def search_music(query, token):
    from yandex_music import Client

    client = Client(token).init()
    found = client.search(query, type_="track")
    tracks = found.tracks.results if found and found.tracks else []
    return client, tracks


def check_music(token):
    from yandex_music.exceptions import NetworkError, UnauthorizedError

    if not token:
        raise ValueError("Запустите --authorize-yandex-music или укажите токен Музыки.")
    try:
        _, tracks = search_music("Кино Группа крови", token)
    except UnauthorizedError:
        raise ValueError("Яндекс Музыка отклонила токен.") from None
    except NetworkError as exc:
        detail = " (HTTP 451)" if " (451):" in str(exc) else ""
        raise ValueError(f"API Яндекс Музыки недоступен с компьютера моста{detail}.") from None
    if not tracks:
        raise ValueError("Поиск Яндекс Музыки не вернул треков.")
    print("Яндекс Музыка: поиск работает. Воспроизведение не запускалось.")
