"""Supervisor for one native worker. No network-visible worker endpoint."""
from contextlib import contextmanager
import os
from pathlib import Path
import socket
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


def exchange(sock, packet, expected):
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
