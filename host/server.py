"""Loopback-only HTTPS evaluation adapter. No production router listener."""
import ctypes as ct
import datetime as dt
import fcntl
import getpass
import http.server
import json
import os
from pathlib import Path
import re
import ssl
import stat
import sys
import tempfile
import threading
import time
from zoneinfo import ZoneInfo

ROOT = Path(__file__).resolve().parent
LIB = ct.CDLL(str(ROOT / "kahaf.so"))
P, I, S = ct.c_void_p, ct.c_int64, ct.c_char_p
for function, types in {
    "host_provision": [S, P], "host_open": [S, P], "host_close": [],
    "host_login": [S, I, P], "host_logout": [P, I],
    "host_customer": [P, I, I, ct.c_int, P, P, P],
    "host_device": [P, I, I, I, P, P],
}.items():
    getattr(LIB, function).argtypes = types
LIB.host_close.restype = None
LOCK = threading.Lock()
DHAKA = ZoneInfo("Asia/Dhaka")
STATES = ("Invalid", "Blocked", "Expired", "Free", "Active", "Grace")
COOKIE = "__Host-kahaf"
SEAL = "; Path=/; Secure; HttpOnly; SameSite=Strict"
ASSETS = {"/": ("index.html", "text/html"), "/app.js": ("app.js", "text/javascript"),
          "/style.css": ("style.css", "text/css")}


def private(path):
    info = path.lstat()
    if not stat.S_ISREG(info.st_mode) or info.st_uid != os.getuid() or info.st_mode & 0o077:
        raise ValueError("Private file required")
    return path.read_bytes()


def provision(folder, password, rotate=False):
    target = folder / "admin.verifier"
    if rotate:
        if len(private(target)) != 48:
            raise ValueError("Bad verifier")
    elif target.exists():
        raise ValueError("Already provisioned")
    data = ct.create_string_buffer(48)
    if b"\0" in password or LIB.host_provision(password, data):
        raise ValueError("Expected 12 to 256 password bytes")
    with tempfile.NamedTemporaryFile(dir=folder, delete=False) as tmp:
        tmp.write(data.raw)
        tmp.flush()
        os.fsync(tmp.fileno())
    os.replace(tmp.name, target)
    fd = os.open(folder, os.O_RDONLY | os.O_DIRECTORY)
    try:
        os.fsync(fd)
    finally:
        os.close(fd)


def cursor(value):
    if not isinstance(value, str) or not re.fullmatch(r"0|[1-9][0-9]{0,18}", value):
        raise ValueError
    number = int(value)
    if number >= 2**63:
        raise ValueError
    return number


def read_record(route, body, ticket, now):
    after = cursor(body["after"])
    if route == "/api/customers":
        if set(body) != {"after"}:
            raise ValueError
        fields = (I * 6)()
        name, phone = ct.create_string_buffer(129), ct.create_string_buffer(33)
        day = int(dt.datetime.now(DHAKA).strftime("%Y%m%d"))
        rc = LIB.host_customer(ticket, now, after, day, fields, name, phone)
        if not rc:
            ident, count, cap, fee, end, state = fields
            return 200, dict(id=str(ident), name=name.value.decode(), phone=phone.value.decode(),
                             devices=count, cap=cap, fee=str(fee), end=str(end), state=STATES[state])
    else:
        if set(body) != {"after", "owner"}:
            raise ValueError
        ident, mac = I(), ct.create_string_buffer(13)
        owner = cursor(body["owner"])
        if not owner:
            raise ValueError
        rc = LIB.host_device(ticket, now, owner, after, ct.byref(ident), mac)
        if not rc:
            return 200, dict(id=str(ident.value), mac=mac.value.decode())
    if rc == -2:
        return 200, None
    return (403 if rc == -5 else 503), {}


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
                self.headers.get("Sec-Fetch-Site", "none") in ("none", "same-origin"))

    def do_GET(self):
        if not self.local():
            return self.reply(403, {})
        if self.path not in ASSETS:
            return self.reply(404, {})
        path, mime = ASSETS[self.path]
        self.reply(200, (ROOT / path).read_bytes(), mime=mime)

    def do_POST(self):
        if not self.local() or self.headers.get_all("Origin") != ["https://" + self.server.host]:
            return self.reply(403, {})
        if self.path not in ("/api/login", "/api/logout", "/api/customers", "/api/devices"):
            return self.reply(404, {})
        lengths = self.headers.get_all("Content-Length", [])
        if (self.headers.get_all("Content-Type") != ["application/json"] or
                "Transfer-Encoding" in self.headers or len(lengths) != 1 or
                not re.fullmatch("[0-9]{1,4}", lengths[0]) or int(lengths[0]) > 2048):
            return self.reply(400, {})
        try:
            size = int(lengths[0])
            raw = self.rfile.read(size)
            body = json.loads(raw.decode())
            if len(raw) != size or not isinstance(body, dict):
                raise ValueError
            with LOCK:
                response = self.dispatch(body, int(time.monotonic()))
        except (ValueError, KeyError, RecursionError):
            return self.reply(400, {})
        self.reply(*response)

    def dispatch(self, body, now):
        if self.path == "/api/login":
            password = body["password"]
            if set(body) != {"password"} or not isinstance(password, str) or "\0" in password:
                raise ValueError
            ticket = ct.create_string_buffer(64)
            rc = LIB.host_login(password.encode(), now, ticket)
            if rc:
                return {-5: 403, -6: 429}.get(rc, 503), {}
            return 200, {"csrf": ticket.raw[32:].hex()}, COOKIE + "=" + ticket.raw[:32].hex()
        values = [item.strip()[len(COOKIE)+1:] for line in self.headers.get_all("Cookie", [])
                  for item in line.split(";") if item.strip().startswith(COOKIE + "=")]
        tokens = self.headers.get_all("X-Kahaf-CSRF", [])
        if len(values) != 1 or len(tokens) != 1 or not all(
                re.fullmatch("[0-9a-f]{64}", item) for item in values + tokens):
            return 403, {}
        ticket = ct.create_string_buffer(bytes.fromhex(values[0] + tokens[0]))
        if self.path == "/api/logout":
            if body or LIB.host_logout(ticket, now):
                return 403, {}
            return 200, {}, COOKIE + "=; Max-Age=0"
        return read_record(self.path, body, ticket, now)


class Server(http.server.ThreadingHTTPServer):
    daemon_threads = False
    def get_request(self):
        sock, addr = self.socket.accept()
        sock.settimeout(5)
        return self.tls.wrap_socket(sock, server_side=True, do_handshake_on_connect=False), addr

    def handle_error(self, request, client_address):
        pass  # never emit request bodies or secrets


def serve(folder, port):
    verifier = private(folder / "admin.verifier")
    private(folder / "server.key")
    tls = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    tls.minimum_version = ssl.TLSVersion.TLSv1_2
    tls.load_cert_chain(folder / "server.crt", folder / "server.key")
    if len(verifier) != 48 or LIB.host_open(os.fsencode(folder / "billing.db"), verifier):
        raise ValueError("Expected private verifier and existing v2 database")
    try:
        with Server(("127.0.0.1", port), Handler) as server:
            server.tls = tls
            server.host = "127.0.0.1:" + str(server.server_port)
            print("https://" + server.host, flush=True)
            server.serve_forever()
    finally:
        LIB.host_close()


if __name__ == "__main__":
    action, directory, *args = sys.argv[1:]
    root = Path(directory).resolve()
    info = root.stat()
    if info.st_uid != os.getuid() or info.st_mode & 0o077:
        sys.exit("Use an owner-only directory")
    with (root / ".lock").open("a") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        if action == "serve":
            serve(root, int(args[0]) if args else 8443)
        elif action in ("init", "rotate"):
            first = getpass.getpass("New admin password: ")
            if first != getpass.getpass("Repeat: "):
                sys.exit("Passwords differ")
            provision(root, first.encode(), action == "rotate")
        else:
            sys.exit("Expected init, rotate or serve")
