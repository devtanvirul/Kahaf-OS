"""Exercise the actual local protocol as a non-root user, natively or under QEMU."""
import os
from pathlib import Path
import secrets
import socket
import struct
import subprocess
import sys
import time
from route import internet

folder = Path(sys.argv[1]).resolve()
command = sys.argv[2:]
state = folder / "state"
runtime = folder / "run"
control = runtime / "control.sock"
password = secrets.token_hex(16).encode()
assert os.geteuid() and os.getegid()
runtime.mkdir(mode=0o700)
service = command + ["service", str(state), str(runtime)]


def refuse(args, data=None):
    p = subprocess.run(args, input=data, capture_output=True, timeout=15)
    assert p.returncode == 1 and not p.stdout and not p.stderr, (p.returncode, p.stderr[:300])


def exchange(data):
    with socket.socket(socket.AF_UNIX, socket.SOCK_SEQPACKET) as sock:
        sock.settimeout(15)
        sock.connect(str(control))
        sock.sendall(data)
        return sock.recv(512)


def launch(*names):
    p = subprocess.Popen(service + list(names), stdin=subprocess.DEVNULL)
    try:
        until = time.monotonic()+15
        while p.poll() is None and time.monotonic()<until:
            try:
                assert exchange(b"\x01\x05") == b"\x04"
                return p
            except (FileNotFoundError, ConnectionRefusedError):
                time.sleep(.05)
        raise AssertionError("service did not start")
    except BaseException:
        p.kill()
        p.wait()
        raise


def login():
    reply = exchange(b"\x01\x01"+password)
    assert len(reply)==65 and reply[0]==0, (len(reply),reply[:1])
    return reply[1:]


refuse(service)
assert not control.exists() and not state.exists()
subprocess.run(command+["bootstrap", str(folder)], input=password, check=True, timeout=30)
db = state / "billing.db"
before = db.read_bytes()
runtime.chmod(0o755)
refuse(service)
runtime.chmod(0o700)
control.write_bytes(b"preserve")
refuse(service)
assert control.read_bytes()==b"preserve"
control.unlink()
control.symlink_to(db)
refuse(service)
assert control.is_symlink()
control.unlink()
p = launch()
try:
    assert control.is_socket() and control.stat().st_mode & 0o777 == 0o600
    refuse(service)
    refuse(command+["recover", str(state)], password)
    assert exchange(b"\x01\x03"+bytes(72)) == b"\x02"
    assert exchange(b"\x01\x01"+b"x"*257) == b""
    for op in (42, 43, 44):
        assert exchange(bytes([1, op])+bytes(64)) == b"\x02", op
        assert exchange(bytes([1, op])) == exchange(bytes([1, op])+bytes(65)) == b"\x04", op
    ticket = login()
    request = b"\x01\x03"+ticket+struct.pack(">Q",0)
    assert exchange(request)==b"\x01"  # end of empty customer list
    assert exchange(b"\x01\x2a"+ticket)[0] == 0
    links = exchange(b"\x01\x2b"+ticket)
    assert len(links) == 276 and links[1:67] == (bytes(17)+b"\xff"*16)*2  # no names supplied
    # The machine of the test may have a default route, and then its device is the WAN.
    assert links[67:83].rstrip(b"\0").decode() == internet() and bool(links[83]) == bool(internet()), \
        (links[67:100], internet(), Path("/proc/net/route").read_text())
    assert exchange(b"\x01\x2c"+ticket) == bytes(57)  # an empty store has true zeros
    assert exchange(b"\x01\x02"+ticket)==b"\x00"
    assert exchange(request)==exchange(b"\x01\x2a"+ticket)==b"\x02"
    old = login()
finally:
    p.terminate()
    assert p.wait(timeout=10)==0
assert not control.exists()
p = launch()
try:
    assert exchange(b"\x01\x03"+old+bytes(8))==b"\x02"
    lost = login()
finally:
    p.kill()
    p.wait(timeout=10)
assert control.is_socket()
for extra in (["a"], ["a", "b"], ["a", "b", "c", "d"]):
    assert subprocess.run(service+extra, stdin=subprocess.DEVNULL, capture_output=True, timeout=15).returncode == 2
p = launch("missing0", "../etc", "-")
try:
    assert exchange(b"\x01\x03"+lost+bytes(8))==b"\x02"
    links = exchange(b"\x01\x2b"+login())
    rows = [links[1+i*33:34+i*33] for i in range(3)]
    assert [(r[:16].rstrip(b"\0"), r[16]) for r in rows[:2]] == [(b"missing0", 4), (b"", 1)]
    assert rows[2][:16].rstrip(b"\0").decode() == internet()
    assert all(r[17:] == b"\xff"*16 for r in rows[:2])
finally:
    p.terminate()
    assert p.wait(timeout=10)==0
assert not control.exists() and db.read_bytes()==before
print("PASS private service, singleton, lock, authentication, logout, stop, crash recovery and unchanged DB")
