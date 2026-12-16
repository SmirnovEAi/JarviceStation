from urllib.request import HTTPRedirectHandler, build_opener, Request
import json


class RedirectDisabled(HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        return None


OPENER = build_opener(RedirectDisabled())


def json_call(url, *, method="GET", headers=None, data=None, timeout=10, opener=OPENER):
    headers = dict(headers or {})
    if isinstance(data, dict):
        headers["Content-Type"] = "application/json"
        data = json.dumps(data, ensure_ascii=False).encode()
    with opener.open(Request(url, data=data, method=method, headers=headers), timeout=timeout) as response:
        raw = response.read(2_000_001)
        if len(raw) > 2_000_000:
            raise ValueError("Слишком большой ответ API.")
        return json.loads(raw) if raw else {}
