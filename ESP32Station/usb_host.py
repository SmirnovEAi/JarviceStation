"""Mac-only jarvice.local alias. No /etc/hosts, remote listeners or trust changes."""
from http.server import ThreadingHTTPServer, BaseHTTPRequestHandler
from pathlib import Path
import re
import socket
import ssl
import subprocess
import sys
import tempfile
import threading

NAME = "jarvice.local"
IP_BOUND_IF = 25  # Darwin netinet/in.h
LOOP = "127.0.0.1"


def tls_context(path):
    pem = Path(path).read_bytes()
    blocks = re.findall(rb'R"tls\((.*?)\)tls"', pem, re.S)
    if len(blocks) != 2 or not blocks[0].startswith(b"-----BEGIN CERTIFICATE-----"):
        raise ValueError("Invalid local TLS header")
    context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    context.minimum_version = ssl.TLSVersion.TLSv1_2
    # SSLContext requires a path. A 0600 temporary file is removed before serving.
    with tempfile.NamedTemporaryFile() as chain:
        chain.write(b"\n".join(blocks))
        chain.flush()
        context.load_cert_chain(chain.name)
    return context


class LocalOnly(ThreadingHTTPServer):
    def server_bind(self):
        # macOS permits a non-privileged listener on a standard port when bound
        # to an interface. Scope to lo0 BEFORE binding and verify the restriction.
        if sys.platform != "darwin":
            raise OSError("Requires macOS")
        loop = socket.if_nametoindex("lo0")
        self.socket.setsockopt(socket.IPPROTO_IP, IP_BOUND_IF, loop)
        if not loop or self.socket.getsockopt(socket.IPPROTO_IP, IP_BOUND_IF) != loop:
            raise OSError("Cannot restrict listener to lo0")
        self.socket.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        self.socket.bind(self.server_address)
        self.server_name = NAME
        self.server_port = self.socket.getsockname()[1]

    def verify_request(self, request, address):
        return address[0] == LOOP and request.getsockname()[0] == LOOP

    def finish_request(self, request, address):
        request.settimeout(10)
        try:
            if self.server_port == 443:
                with self.context.wrap_socket(request, server_side=True) as tls:
                    super().finish_request(tls, address)
            else:
                super().finish_request(request, address)
        except (OSError, ssl.SSLError):
            pass


class Redirect(BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def do_GET(self):
        if self.headers.get("Host") not in {NAME, NAME + ":80"} or self.path != "/":
            self.send_error(404)
            return
        self.send_response(302)
        self.send_header("Location", "https://" + NAME + "/")
        self.send_header("Cache-Control", "no-store")
        self.send_header("Content-Length", "0")
        self.end_headers()


class UsbName:
    """A local DNS-SD registration exists only while the paired USB device is present."""
    def __init__(self, panel, handler, header, present):
        self.panel, self.handler, self.header = panel, handler, header
        self.present = present
        self.servers, self.publisher = [], None

    def start(self):
        if self.publisher and self.publisher.poll() is None:
            return
        self.stop()
        context = tls_context(self.header)
        try:
            for port, handler in ((443, self.handler), (80, Redirect)):
                srv = LocalOnly(("", port), handler)
                srv.context, srv.board, srv.auth = context, self.panel.board, self.panel.auth
                srv.hosts, srv.scheme = {NAME, NAME + ":443"}, "https"
                threading.Thread(target=srv.serve_forever, args=(.15,), daemon=True).start()
                self.servers.append(srv)
            self.publisher = subprocess.Popen(
                ["/usr/bin/dns-sd", "-lo", "-P", "Jarvice USB", "_https._tcp", "local.",
                 "443", NAME + ".", LOOP], stdin=subprocess.DEVNULL,
                stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        except Exception:
            self.stop()
            raise

    def stop(self):
        if self.publisher:
            self.publisher.terminate()
            try:
                self.publisher.wait(timeout=2)
            except subprocess.TimeoutExpired:
                self.publisher.kill()
                self.publisher.wait()
            self.publisher = None
        for srv in self.servers:
            srv.shutdown()
            srv.server_close()
        self.servers.clear()

    def watch(self, done):
        try:
            while not done.is_set():
                try:
                    if self.present():
                        self.start()
                    elif self.servers:
                        self.stop()
                except (ValueError, OSError):
                    # Preserve the explicit 127.0.0.1 fallback if a port is occupied.
                    done.wait(4)
                done.wait(1)
        finally:
            self.stop()
