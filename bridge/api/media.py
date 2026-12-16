"""Use the public Spotify Web API and music links, never extract audio."""

import re
import threading
import time
from urllib.parse import urlencode
from urllib.error import HTTPError

from utils.config import setting_value
from utils.http import json_call


def youtube(settings, query):
    key = setting_value(settings, "YOUTUBE_API_KEY")
    if key:
        params = urlencode(dict(part="snippet", type="video", videoCategoryId=10, q=query, maxResults=1))
        data = json_call(
            "https://www.googleapis.com/youtube/v3/search?" + params, headers={"X-Goog-Api-Key": key}
        )
        tracks = [(x["id"]["videoId"], x["snippet"]["title"]) for x in data.get("items", [])]
    else:
        from ytmusicapi import YTMusic

        tracks = [
            (x["videoId"], x["title"])
            for x in YTMusic().search(query, filter="songs", limit=3)
            if x.get("videoId")
        ]
    if not tracks:
        return {"ok": False, "message": "В YouTube Music ничего не найдено."}
    video, title = tracks[0]
    if not re.fullmatch(r"[\w-]{11}", video, re.ASCII):
        raise ValueError("Неверный ответ YouTube.")
    return {"ok": True, "message": title, "link": "https://music.youtube.com/watch?v=" + video}


class SpotifySession:
    """Serialize PKCE refresh; keep replacements in process memory until restart."""

    def __init__(self):
        self.lock = threading.Lock()
        self.source = None
        self.expires = 0

    def token(self, settings):
        refresh = setting_value(settings, "SPOTIFY_REFRESH_TOKEN")
        if not refresh:
            return setting_value(settings, "SPOTIFY_ACCESS_TOKEN")
        client = setting_value(settings, "SPOTIFY_CLIENT_ID")
        if not client:
            raise ValueError("Для Spotify PKCE укажите Client ID.")
        with self.lock:
            if self.source != (client, refresh):
                self.source = (client, refresh)
                self.refresh = refresh
                self.expires = 0
            if time.monotonic() >= self.expires:
                data = urlencode(
                    dict(grant_type="refresh_token", client_id=client, refresh_token=self.refresh)
                )
                tokens = json_call(
                    "https://accounts.spotify.com/api/token",
                    method="POST",
                    data=data.encode(),
                    headers={"Content-Type": "application/x-www-form-urlencoded"},
                )
                self.access = tokens["access_token"]
                self.refresh = tokens.get("refresh_token") or self.refresh
                self.expires = time.monotonic() + int(tokens["expires_in"]) - 60
            return self.access


SPOTIFY = SpotifySession()


def spotify(settings, query, play=False):
    token = SPOTIFY.token(settings)
    if not token:
        raise ValueError("Укажите токен Spotify в настройках.")
    headers = {"Authorization": "Bearer " + token}
    params = urlencode(dict(q=query, type="track", limit=1))
    root = "https://api.spotify.com/v1"
    tracks = json_call(root + "/search?" + params, headers=headers)["tracks"]["items"]
    if not tracks:
        return {"ok": False, "message": "В Spotify ничего не найдено."}
    track = tracks[0]
    if not re.fullmatch(r"[a-zA-Z0-9]+", track["id"]):
        raise ValueError("Неверный ответ Spotify.")
    result = {"ok": True, "message": track["name"], "link": "https://open.spotify.com/track/" + track["id"]}
    if play:
        try:
            json_call(
                root + "/me/player/play",
                method="PUT",
                headers=headers,
                data={"uris": ["spotify:track:" + track["id"]]},
            )
        except HTTPError as exc:
            if exc.code not in (403, 404):
                raise
            return result | {
                "ok": False,
                "message": "Проверьте Premium, право управления и активный плеер Spotify.",
            }
    return result
