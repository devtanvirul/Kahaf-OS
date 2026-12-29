"""Loopback-only HTTPS evaluation adapter. No production router listener."""
from contextlib import nullcontext
import getpass
import http.server
import json
import os
from pathlib import Path
import re
import signal
import ssl
import stat
import sys
import threading
import worker
import management
from first_run import FirstRun

ROOT = Path(__file__).resolve().parent
LOCK = threading.Lock()
COOKIE = "__Host-kahaf"
SEAL = "; Path=/; Secure; HttpOnly; SameSite=Strict"
SETUP = {"/": ("setup.html", "text/html"), "/setup.js": ("setup.js", "text/javascript"),
         "/style.css": ("style.css", "text/css")}
ASSETS = {"/": ("index.html", "text/html"), "/app.js": ("app.js", "text/javascript"),
          "/style.css": ("style.css", "text/css")}


def unique_fields(pairs):
    result = dict(pairs)
    if len(result) != len(pairs):
        raise ValueError
    return result


def private(path):
    info = path.lstat()
    if not stat.S_ISREG(info.st_mode) or info.st_uid != os.getuid() or info.st_mode & 0o077:
        raise ValueError("Private file required")
    return path.read_bytes()


def provision(folder, password, rotate=False):
    worker.credentials(folder, password, "rotate" if rotate else "init")


class Handler(http.server.BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def reply(self, status, result, cookie=None, mime="application/json"):
        data = result if isinstance(result, bytes) else json.dumps(result).encode()
        self.send_response(status)
        self.send_header("Content-Type", mime + "; charset=utf-8")
        self.send_header("Content-Length", str(len(data)))
        self.send_header("Cache-Control", "no-store")
        self.send_header("X-Content-Type-Options", "nosniff")
        self.send_header("Referrer-Policy", "no-referrer")
        self.send_header("Content-Security-Policy",
                         "default-src 'none'; script-src 'self'; style-src 'self'; "
                         "connect-src 'self'; frame-ancestors 'none'; base-uri 'none'; form-action 'none'")
        if cookie:
            self.send_header("Set-Cookie", cookie + SEAL)
        self.end_headers()
        self.wfile.write(data)

    def local(self):
        return (self.headers.get_all("Host") == [self.server.host] and
                self.headers.get_all("Sec-Fetch-Site", []) in ([], ["none"], ["same-origin"]))

    def do_GET(self):
        if not self.local():
            return self.reply(403, {})
        assets = SETUP if self.server.setup else ASSETS
        if self.path not in assets:
            return self.reply(404, {})
        path, mime = assets[self.path]
        data = (ROOT / path).read_bytes()
        if self.server.reports and path == "app.js":
            data += b"\n" + (ROOT / "reports.js").read_bytes()
            if self.server.payments:
                data += b"\n" + b"\n".join((ROOT / f"{name}.js").read_bytes() for name in ("payments", "art", "phone"))
                # Its sample pages, without the button in the customer card.
                data += b"\n" + (ROOT / "preview.js").read_bytes().split(b"\nasync function openPreview")[0]
            else:
                data += b"\n" + (ROOT / "paired.js").read_bytes()
        if self.server.reports and path == "style.css":
            data += b"\n" + (ROOT / "reports.css").read_bytes()
        self.reply(200, data, mime=mime)

    def do_POST(self):
        if not self.local() or self.headers.get_all("Origin") != ["https://" + self.server.host]:
            return self.reply(403, {})
        routes = ("/api/setup",) if self.server.setup else (
            "/api/login", "/api/logout", "/api/customers", "/api/devices")
        if self.server.reports:
            routes += ("/api/billing", "/api/quote")
            if not self.server.payments:
                routes += ("/api/usage", "/api/pair-review", "/api/pair-check", "/api/pair-cancel",
                           "/api/traffic-preview", "/api/traffic-check", "/api/traffic-cancel")
        if self.server.payments:
            routes += ("/api/ledger-copy", "/api/ledger-review", "/api/ledger-stage",
                       "/api/ledger-extra", "/api/ledger-cancel",
                       "/api/portal-read", "/api/portal-review", "/api/portal-confirm",
                       "/api/review", "/api/confirm", "/api/collection", "/api/note",
                       "/api/customer-review", "/api/customer-confirm", "/api/profile", "/api/device-review",
                       "/api/plan", "/api/plan-review", "/api/rates", "/api/rates-review")
        if self.path not in routes:
            return self.reply(404, {})
        lengths = self.headers.get_all("Content-Length", [])
        if (self.headers.get_all("Content-Type") != ["application/json"] or
                "Transfer-Encoding" in self.headers or len(lengths) != 1 or
                not re.fullmatch("[0-9]{1,4}", lengths[0]) or int(lengths[0]) > 2048):
            return self.reply(400, {})
        try:
            size = int(lengths[0])
            raw = self.rfile.read(size)
            body = json.loads(raw.decode(), object_pairs_hook=unique_fields)
            if len(raw) != size or not isinstance(body, dict):
                raise ValueError
            with LOCK:
                response = self.dispatch(body)
        except (ValueError, KeyError, RecursionError):
            return self.reply(400, {})
        if response[0] in (403, 503) and not self.server.setup:
            self.reply(response[0], {}, COOKIE + "=; Max-Age=0")
        else:
            self.reply(*response)

    def dispatch(self, body):
        if self.server.setup:
            return self.server.setup.submit(body)
        sock = self.server.worker
        if self.path == "/api/login":
            password = body["password"]
            if set(body) != {"password"} or not isinstance(password, str) or "\0" in password:
                raise ValueError
            raw = password.encode()
            if len(raw) > 256:
                raise ValueError
            rc, ticket = worker.exchange(sock, b"\x01\x01" + raw, 64)
            if rc:
                return {2:403, 3:429, 4:400}.get(rc, 503), {}
            return 200, {"csrf": ticket[32:].hex()}, COOKIE + "=" + ticket[:32].hex()
        values = [item.strip()[len(COOKIE)+1:] for line in self.headers.get_all("Cookie", [])
                  for item in line.split(";") if item.strip().startswith(COOKIE + "=")]
        tokens = self.headers.get_all("X-Kahaf-CSRF", [])
        if len(values) != 1 or len(tokens) != 1 or not all(
                re.fullmatch("[0-9a-f]{64}", item) for item in values + tokens):
            return 403, {}
        ticket = bytes.fromhex(values[0] + tokens[0])
        if self.path == "/api/logout":
            if body:
                raise ValueError
            rc, _ = worker.exchange(sock, b"\x01\x02" + ticket, 0)
            if rc:
                return (403 if rc == 2 else 503), {}
            return 200, {}, COOKIE + "=; Max-Age=0"
        pair = {"/api/pair-review":30, "/api/pair-check":31, "/api/pair-cancel":32,
                "/api/traffic-preview":33, "/api/traffic-check":34, "/api/traffic-cancel":35}
        if self.server.reports and not self.server.payments and self.path in pair:
            from usage import portal_action
            return portal_action(sock, pair[self.path], body, ticket)
        portal = {"/api/ledger-copy":25, "/api/ledger-review":26, "/api/ledger-stage":27,
                  "/api/ledger-extra":28, "/api/ledger-cancel":29,
                  "/api/portal-read":22, "/api/portal-review":23, "/api/portal-confirm":24}
        if self.server.payments and self.path in portal:
            from usage import portal_action
            return portal_action(sock, portal[self.path], body, ticket)
        actions = {"/api/customer-review":14, "/api/customer-confirm":15, "/api/profile":16,
                   "/api/device-review":17, "/api/plan":18, "/api/plan-review":19,
                   "/api/rates":20, "/api/rates-review":21}
        if self.server.payments and self.path in actions:
            from usage import customer_action
            return customer_action(sock, actions[self.path], body, ticket)
        if self.server.payments and self.path == "/api/note":
            from usage import payment_note
            return payment_note(sock, body, ticket)
        if self.server.payments and self.path == "/api/collection":
            from usage import collection
            return collection(sock, body, ticket)
        if self.server.payments and self.path in ("/api/review", "/api/confirm"):
            from usage import payment
            return payment(sock, body, ticket, self.path == "/api/review")
        if self.path == "/api/quote" and self.server.reports:
            from usage import read_quote
            return read_quote(sock, body, ticket)
        if self.path == "/api/billing" and self.server.reports:
            from usage import read_billing
            return read_billing(sock, body, ticket)
        if self.path == "/api/usage" and self.server.reports:
            from usage import read_usage
            return read_usage(sock, body, ticket)
        return worker.read_record(sock, self.path, body, ticket)


class Server(http.server.ThreadingHTTPServer):
    daemon_threads = False

    def server_bind(self):
        self.socket.close()
        self.socket = management.loopback(self.server_address[1])
        self.server_address = self.socket.getsockname()
        self.server_name, self.server_port = self.server_address

    def get_request(self):
        sock, addr = self.socket.accept()
        sock.settimeout(5)
        return self.tls.wrap_socket(sock, server_side=True, do_handshake_on_connect=False), addr

    def handle_error(self, request, client_address):
        pass  # never emit request bodies or secrets


def serve(folder, port, action):
    private(folder / "server.key")
    tls = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    tls.minimum_version = ssl.TLSVersion.TLSv1_2
    tls.load_cert_chain(folder / "server.crt", folder / "server.key")
    data = folder / "state" if action == "serve-state" else folder
    if action in ("panel", "reports", "payments-lab"):
        transport = nullcontext(worker.Service(folder))
    elif action == "setup":
        transport = FirstRun(folder)
    else:
        transport = worker.start(data)
    with transport as channel:
        with Server(("127.0.0.1", port), Handler) as server:
            server.payments = action == "payments-lab"
            server.reports = action == "reports" or server.payments
            server.setup = channel if action == "setup" else None
            server.worker = None if server.setup else channel
            server.tls = tls
            server.host = "127.0.0.1:" + str(server.server_port)
            print("https://" + server.host, flush=True)
            server.serve_forever()


if __name__ == "__main__":
    action, directory, *args = sys.argv[1:]
    root = Path(directory).resolve()
    info = root.stat()
    if info.st_uid != os.getuid() or info.st_mode & 0o077:
        sys.exit("Use an owner-only directory")
    if action in ("serve", "setup", "serve-state", "panel", "reports", "payments-lab"):
        signal.signal(signal.SIGTERM, lambda *_: sys.exit(0))
        serve(root, int(args[0]) if args else 8443, action)
    elif action in ("init", "rotate", "recover"):
        if not sys.stdin.isatty():
            sys.exit("Use a private terminal")
        first = getpass.getpass("New admin password: ")
        if first != getpass.getpass("Repeat: "):
            sys.exit("Passwords differ")
        worker.credentials(root, first.encode(), action)
    else:
        sys.exit("Expected init, rotate, recover, setup, panel, serve-state, reports, payments-lab or serve")
