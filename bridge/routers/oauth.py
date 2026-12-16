"""Use the existing loopback dashboard as the exact OAuth redirect URI."""

from urllib.parse import urlsplit


def handle(handler, chat):
    path = urlsplit(handler.path)
    if path.path not in ("/auth/start", "/auth/callback", "/auth/disconnect"):
        return False
    if (
        handler.role != "admin"
        or handler.client_address[0] != "127.0.0.1"
        or getattr(handler.server, "secure_dashboard", False)
        or handler.headers.get("Host") != f"127.0.0.1:{handler.server.server_port}"
    ):
        handler.respond(
            403, {"ok": False, "message": "Откройте панель администратора по HTTP на 127.0.0.1 моста."}
        )
        return True
    if chat is None:
        raise ValueError("Подключите C3 по USB и запустите мост с --board-serial и --chatgpt-board.")
    callback = f"http://127.0.0.1:{handler.server.server_port}/auth/callback"
    if path.path == "/auth/start" and handler.command == "POST":
        handler.respond(200, {"url": chat.start(callback)})
    elif path.path == "/auth/disconnect" and handler.command == "POST":
        revoked = chat.disconnect()
        handler.respond(
            200,
            {
                "ok": True,
                "message": "Выход выполнен."
                if revoked
                else "Данные удалены с платы. Отзыв не подтверждён, отключите приложение в ChatGPT.",
            },
        )
    elif path.path == "/auth/callback" and handler.command == "GET":
        try:
            chat.finish(path.query, callback)
        except Exception:
            handler.respond(
                400, {"ok": False, "message": "Вход не завершён. Проверьте согласие, доступ плана и USB."}
            )
            return True
        handler.send_response(303)
        handler.send_header("Location", "/")
        handler.send_header("Cache-Control", "no-store")
        handler.send_header("Referrer-Policy", "no-referrer")
        handler.end_headers()
    else:
        handler.respond(405, {"ok": False, "message": "Неверный метод."})
    return True
