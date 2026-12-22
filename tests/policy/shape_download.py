"""Real, customer-initiated TCP downloads on the disposable routed links."""
import errno
from pathlib import Path
import socket
import sys
import time

root, role, generation, family = sys.argv[1:]
root = Path(root)
old = generation == "old"
ipv6 = family == "6"
af = socket.AF_INET6 if ipv6 else socket.AF_INET
local = "2001:db8:1::4" if ipv6 else "192.0.2.4"
remote = "2001:db8:2::2" if ipv6 else "198.51.100.2"
reuse = generation == "reuse"
port = 45200 if old or reuse else 45201
source_port = 45100 if old or reuse else 45101
if generation in ("v4only", "renew6"):
    port = 45202 if ipv6 else 45203
    source_port = port - 100
tag = bytes([int(family) + {"old":0, "new":100, "reuse":200, "v4only":30, "renew6":40}[generation]])
prefix = root / (generation + family)
cap = 6 if old or generation in ("v4only", "renew6") else 4
warmup = 256_000
length = cap * 500_000  # Four seconds at the configured ceiling.


def wait_for(path):
    limit = time.monotonic() + 35
    while not path.exists():
        assert time.monotonic() < limit, path
        time.sleep(.025)


def retired(stream):
    # Neither endpoint closes first. Force outstanding bytes on each side.
    # A Python deadline or a successful read is NOT kernel retirement.
    wait_for(root / "unshaped")
    marker = tag
    if role == "client":
        stream.sendall(marker)
    assert stream.recv(1) == marker
    if role == "server":
        stream.sendall(marker)
    else:
        prefix.with_suffix(".exchanged").touch()
    wait_for(root / "moved")
    stream.setsockopt(socket.IPPROTO_TCP, socket.TCP_USER_TIMEOUT, 5000)
    stream.settimeout(12)
    try:
        stream.sendall(b"retired-" + role.encode())
        data = stream.recv(64)
        raise AssertionError(("old stream delivered bytes or FIN", role, family, data))
    except OSError as exc:
        assert exc.errno in (errno.ECONNRESET, errno.ETIMEDOUT, errno.EPIPE), repr(exc)
        print("TCP retired", family, role, errno.errorcode[exc.errno], flush=True)


def receive(stream, count):
    while count:
        data = stream.recv(min(count, 65536))
        assert data and data == tag * len(data), (generation, family, count, data[:16])
        count -= len(data)


with socket.socket(af, socket.SOCK_STREAM) as sock:
    sock.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    sock.settimeout(12)
    if role == "server":
        if ipv6:
            sock.setsockopt(socket.IPPROTO_IPV6, socket.IPV6_V6ONLY, 1)
        sock.bind((remote, port))
        sock.listen(1)
        prefix.with_suffix(".listen").touch()
        stream, peer = sock.accept()
        with stream:
            assert peer[0] == (local if ipv6 else "198.51.100.1"), peer
            assert peer[1] == source_port, (generation, family, peer)
            stream.settimeout(12)
            stream.sendall(tag * (length + warmup))
            assert stream.recv(1) == b"!"
            if old:
                prefix.with_suffix(".received").touch()
                retired(stream)
    else:
        wait_for(prefix.with_suffix(".listen"))
        sock.bind((local, source_port))
        sock.connect((remote, port))
        receive(sock, warmup)
        start = time.monotonic()
        receive(sock, length)
        rate = length * 8 / (time.monotonic() - start) / 1e6
        print("TCP download Mbps", family, generation, round(rate, 3), flush=True)
        assert .70 * cap < rate < 1.17 * cap, rate
        sock.sendall(b"!")
        if old:
            retired(sock)
        else:
            assert sock.recv(1) == b""
