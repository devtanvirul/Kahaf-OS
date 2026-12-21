"""Exercise the C worker with disposable records, real Linux process credentials and no HTTP."""
from contextlib import contextmanager
import hashlib
import os
from pathlib import Path
import secrets
import socket
import sqlite3
import struct
import subprocess
import sys
import time
import worker

root = Path(sys.argv[1])
db = root / "billing.db"
auth = root / "admin.verifier"
original = hashlib.sha256(db.read_bytes()).digest()
pw = secrets.token_hex(20).encode()
new = secrets.token_hex(20).encode()


def refuse(action, secret):
    result = subprocess.run([worker.BINARY, action, root], input=secret,
                            capture_output=True, timeout=10)
    assert result.returncode == 1 and not result.stdout and not result.stderr


def unavailable():
    client, child = socket.socketpair(socket.AF_UNIX, socket.SOCK_SEQPACKET)
    with client, child:
        result = subprocess.run([worker.BINARY, "serve", root], stdin=child,
                                capture_output=True, timeout=5)
        assert result.returncode == 1 and not result.stdout and not result.stderr


@contextmanager
def login_window(channel):
    # Instrumented ARM64 password verification can outlast the host harness.
    # Keep the release deadline and restore it before any non-login operation.
    previous = channel.gettimeout()
    if os.environ.get("SANITIZE") == "1":
        channel.settimeout(15)
    start = time.monotonic()
    try:
        yield
    finally:
        print(f"worker login elapsed={time.monotonic()-start:.3f}s", flush=True)
        if channel.fileno() >= 0:
            channel.settimeout(previous)


def login(channel, password):
    with login_window(channel):
        rc, token = worker.exchange(channel, b"\x01\x01"+password, 64)
    assert rc == 0 and len(token) == 64
    return token


def packet(channel, data, status):
    channel.sendall(data)
    assert channel.recv(512) == bytes([status])


unavailable()
refuse("init", b"short")
refuse("init", pw + b"\x00x")
refuse("rotate", pw)
worker.credentials(root, pw, "init")
assert auth.stat().st_mode & 0o777 == 0o600
assert auth.stat().st_size == 48 and pw not in auth.read_bytes()
refuse("init", new)
auth.chmod(0o644)
unavailable()
auth.chmod(0o600)
root.chmod(0o755)
unavailable()
root.chmod(0o700)

with worker.start(root) as channel:
    refuse("rotate", new)
    refuse("recover", new)
    refuse("browser-recover", new)
    unavailable()
    for data in (b"x", b"\x02\x01"+pw, b"\x01\x05", b"\x01\x01"+pw+b"\0",
                 b"\x01\x01"+b"z"*257, b"\x01\x04"+bytes(79)):
        packet(channel, data, 4)
    first = login(channel, pw)
    read = b"\x01\x03"+first+bytes(8)
    packet(channel, read+b"x", 4)
    packet(channel, read[:2]+bytes(64)+bytes(8), 2)
    assert worker.read_record(channel, "/api/customers", {"after":"0"}, first)[1]["fee"] == "500"
    packet(channel, b"\x01\x04"+first+bytes(8)+bytes(8), 4)
    packet(channel, b"\x01\x03"+first+struct.pack(">Q", 2**63), 4)
    assert worker.read_record(channel, "/api/devices", {"owner":"1","after":"0"}, first)[1]["id"] == "11"
    second = login(channel, pw)
    assert first != second
    packet(channel, read, 2)
    packet(channel, b"\x01\x02"+second, 0)

# An unrelated child with a copied socket and valid ticket is not the supervisor.
client, child = socket.socketpair(socket.AF_UNIX, socket.SOCK_SEQPACKET)
with client, child, subprocess.Popen([worker.BINARY, "serve", root], stdin=child,
                                     stderr=subprocess.PIPE) as proc:
    child.close()
    client.settimeout(5)
    assert client.recv(3) == b"K1"
    ticket = login(client, pw)
    pid = os.fork()
    if not pid:
        client.sendall(b"\x01\x03"+ticket+bytes(8))
        os._exit(0)
    assert os.waitpid(pid, 0)[1] == 0
    assert client.recv(512) == b""
    assert proc.wait(timeout=5) == 1 and not proc.stderr.read()

with worker.start(root) as channel:
    packet(channel, b"\x01\x03"+ticket+bytes(8), 2)
    login(channel, pw)
auth.write_bytes(b"damaged")
refuse("browser-recover", new)
unavailable()
refuse("rotate", new)
worker.credentials(root, new, "recover")
with worker.start(root) as channel:
    with login_window(channel):
        packet(channel, b"\x01\x01"+pw, 2)
    login(channel, new)
auth.unlink()
auth.symlink_to(db)
unavailable()
refuse("recover", new)
auth.unlink()
worker.credentials(root, new, "recover")
assert hashlib.sha256(db.read_bytes()).digest() == original
db.rename(root / "saved.db")
refuse("browser-recover", new)
unavailable()
assert not db.exists()
with sqlite3.connect(db) as conn:
    conn.execute("CREATE TABLE unrelated(id INTEGER)")
unavailable()
refuse("browser-recover", new)
print("PASS private worker, supervisor PID, invalid frames, restart, recovery, file checks and unchanged DB")
