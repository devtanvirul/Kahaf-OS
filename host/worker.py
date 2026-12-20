"""Supervisor for one native worker. No network-visible worker endpoint."""
from contextlib import contextmanager
import os
from pathlib import Path
import socket
import stat
import struct
import subprocess

BINARY = Path(__file__).resolve().parents[1] / "native" / "kahaf-admin"
STATES = ("Invalid", "Blocked", "Expired", "Free", "Active", "Grace")


def credentials(folder, password, action):
    if action not in ("init", "rotate", "recover", "bootstrap") or len(password) > 256:
        raise ValueError("Invalid offline operation")
    result = subprocess.run([BINARY, action, folder], input=password, timeout=10)
    if result.returncode:
        raise ValueError("Check private state, stopped service and password length")


@contextmanager
def start(folder):
    client, child = socket.socketpair(socket.AF_UNIX, socket.SOCK_SEQPACKET)
    with client, child:
        client.settimeout(5)
        with subprocess.Popen([BINARY, "serve", folder], stdin=child,
                              env=dict(os.environ, TZ="Asia/Dhaka")) as proc:
            child.close()
            try:
                if client.recv(3) != b"K1":
                    raise RuntimeError("Native startup failed")
                yield client
            finally:
                client.close()
                try:
                    proc.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    proc.kill()
                    proc.wait()
                if proc.returncode:
                    raise RuntimeError("Native worker stopped unexpectedly")


class Service:
    """Private local client. Use one new connection per request, never spawn a worker."""
    def __init__(self, folder):
        self.runtime = folder / "run"

    def exchange(self, packet, expected):
        try:
            path = self.runtime / "control.sock"
            uid, gid = os.geteuid(), os.getegid()
            directory, node = self.runtime.lstat(), path.lstat()
            if (not uid or not gid or not stat.S_ISDIR(directory.st_mode) or
                    directory.st_uid != uid or directory.st_mode & 0o077 or
                    not stat.S_ISSOCK(node.st_mode) or node.st_uid != uid or
                    stat.S_IMODE(node.st_mode) != 0o600):
                return 5, b""
            with socket.socket(socket.AF_UNIX, socket.SOCK_SEQPACKET) as client:
                client.settimeout(8)
                client.connect(str(path))
                cred = client.getsockopt(socket.SOL_SOCKET, socket.SO_PEERCRED, struct.calcsize("iII"))
                pid, peer_uid, peer_gid = struct.unpack("iII", cred)
                if pid < 1 or (peer_uid, peer_gid) != (uid, gid):
                    return 5, b""
                return exchange(client, packet, expected)
        except OSError:
            return 5, b""


def exchange(sock, packet, expected):
    if isinstance(sock, Service):
        return sock.exchange(packet, expected)
    # A timeout must never associate a late reply with another request.
    try:
        if sock.send(packet) != len(packet):
            raise OSError
        reply = sock.recv(212)
        if len(reply) == 1 and reply[0] in (1, 2, 3, 4, 5):
            return reply[0], b""
        if len(reply) != expected+1 or reply[0] != 0:
            raise OSError
        return 0, reply[1:]
    except OSError:
        sock.close()
        return 5, b""


def cursor(value):
    if not isinstance(value, str) or not value.isascii() or not value.isdigit() or len(value)>19:
        raise ValueError
    number = int(value)
    if number >= 2**63 or str(number) != value:
        raise ValueError
    return number


def read_record(sock, route, body, ticket):
    after = cursor(body["after"])
    if route == "/api/customers":
        if set(body) != {"after"}:
            raise ValueError
        rc, data = exchange(sock, b"\x01\x03" + ticket + struct.pack(">Q", after), 210)
        if not rc:
            ident, count, cap, fee, end, state, name, phone = struct.unpack(">6Q129s33s", data)
            return 200, dict(id=str(ident), name=name.rstrip(b"\0").decode(),
                             phone=phone.rstrip(b"\0").decode(), devices=count, cap=cap,
                             fee=str(fee), end=str(end), state=STATES[state])
    else:
        if set(body) != {"after", "owner"}:
            raise ValueError
        owner = cursor(body["owner"])
        if not owner:
            raise ValueError
        rc, data = exchange(sock, b"\x01\x04" + ticket + struct.pack(">QQ", owner, after), 20)
        if not rc:
            ident, mac = struct.unpack(">Q12s", data)
            return 200, dict(id=str(ident), mac=mac.decode())
    if rc == 1:
        return 200, None
    return {2:403, 4:400}.get(rc, 503), {}
