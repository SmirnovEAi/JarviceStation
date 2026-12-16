"""Optional explicit HTTP CONNECT relay reachable through the bridge VPN."""

import os
from urllib.parse import urlsplit
from urllib.request import build_opener, ProxyHandler

from utils.http import RedirectDisabled, OPENER, json_call


class OpenAITransport:
    def __init__(self):
        # Direct CONNECT must not be bypassed by system no_proxy rules.
        self.tunnel = build_opener(ProxyHandler({}), RedirectDisabled())

    def open(self, request, timeout):
        target = urlsplit(request.full_url)
        if target.scheme != "https" or target.netloc not in {"api.openai.com", "auth.openai.com"}:
            raise ValueError("Недопустимый адрес OpenAI.")
        proxy = os.getenv("OPENAI_VPN_PROXY")
        if not proxy:
            return OPENER.open(request, timeout=timeout)
        endpoint = urlsplit(proxy)
        if (
            endpoint.scheme != "http"
            or not endpoint.hostname
            or not endpoint.port
            or endpoint.username is not None
            or endpoint.path
            or endpoint.query
            or endpoint.fragment
        ):
            raise ValueError("OPENAI_VPN_PROXY должен быть вида http://vpn-host:port.")
        request.set_proxy(endpoint.netloc, "http")
        return self.tunnel.open(request, timeout=timeout)


OPENAI = OpenAITransport()


def openai_json(url, **kwargs):
    return json_call(url, opener=OPENAI, **kwargs)
