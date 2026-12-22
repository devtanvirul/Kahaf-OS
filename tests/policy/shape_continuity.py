"""An unrelated station must keep both TCP connections and NAT state."""
from pathlib import Path
import socket
import sys
import time

root = Path(sys.argv[1])
server = sys.argv[2] == "server"


def wait(name):
    deadline = time.monotonic()+60
    while not name.exists():
        assert time.monotonic()<deadline, name
        time.sleep(.03)


streams = []
for i, family in enumerate((socket.AF_INET, socket.AF_INET6)):
    upstream = ("2001:db8:2::2" if i else "198.51.100.2", 45300+i)
    sock = socket.socket(family,socket.SOCK_STREAM)
    sock.settimeout(60)
    if server:
        sock.bind(upstream)
        sock.listen(1)
        (root/f"listening{i}").touch()
        conn, peer = sock.accept()
        assert peer[0] == ("2001:db8:1::2" if i else "198.51.100.1")
        sock.close()
    else:
        wait(root/f"listening{i}")
        sock.bind(("2001:db8:1::2" if i else "192.0.2.2",45400+i))
        sock.connect(upstream)
        conn = sock
    conn.settimeout(60)
    streams.append(conn)

for stage in range(5):
    if stage and not server:
        wait(root/f"continue{stage}")
    for i, stream in enumerate(streams):
        token = bytes([10*stage+i])
        if server:
            assert stream.recv(1)==token
            stream.sendall(token)
        else:
            stream.sendall(token)
            assert stream.recv(1)==token
    if not server:
        (root/f"survived{stage}").touch()
for stream in streams:
    stream.close()
if not server:
    print("PASS uninterrupted IPv4 NAT and IPv6 TCP sessions across transfer, rollback, expiry and renewal")
