"""Exercise the native private socket with disposable credentials and files."""
from pathlib import Path
import os
import secrets
import socket
import subprocess
import sys
import tempfile
import time

assert os.geteuid()!=0
binary=sys.argv[1]
child=None


def call(data):
    with socket.socket(socket.AF_UNIX,socket.SOCK_SEQPACKET) as client:
        client.settimeout(8)
        client.connect(str(endpoint))
        client.sendall(data)
        return client.recv(256)


def start():
    global child
    child=subprocess.Popen([binary,state,runtime])
    for _ in range(250):
        assert child.poll() is None
        try:
            assert call(b"bad")==b"\x01"
            return
        except (ConnectionRefusedError,FileNotFoundError):
            time.sleep(.02)
    raise AssertionError("mode worker unavailable")


def login():
    reply=call(b"\x01\x01"+secret)
    assert len(reply)==65 and reply[0]==0
    return reply[1:]


def read(ticket):
    return call(b"\x01\x02"+ticket)


def change(ticket,revision,mode):
    return call(b"\x01\x03"+ticket+revision.to_bytes(8,"big")+bytes([mode]))


def stopped(code):
    child.terminate()
    assert child.wait(timeout=8)==code and not endpoint.exists()


with tempfile.TemporaryDirectory() as tmp:
    state=Path(tmp)/"state"
    runtime=Path(tmp)/"run"
    state.mkdir(mode=0o700)
    runtime.mkdir(mode=0o700)
    endpoint=runtime/"control.sock"
    secret=secrets.token_hex(24).encode()
    held=state/"held"
    installed=state/"installed"
    db=state/"policy-mode.db"
    verifier=state/"admin.verifier"
    subprocess.run([binary,state,"init"],input=secret,check=True)
    try:
        start()
        assert endpoint.stat().st_mode & 0o777==0o600
        assert subprocess.run([binary,state,runtime],timeout=5).returncode==1
        assert call(b"\x01\x01"+secret+b"\x00")==b"\x01"
        assert call(b"\x01\x01"+secret[::-1]+b"x")==b"\x01"
        ticket=login()
        assert read(ticket)==bytes(10)
        assert read(ticket+b"x")==b"\x01"
        assert change(ticket[:-1]+bytes([ticket[-1]^1]),0,1)==b"\x01"
        assert change(ticket,2**63,1)==change(ticket,0,2)==b"\x01"
        assert change(ticket,0,1)==b"\x00"
        assert change(ticket,0,0)==b"\x02"
        (state/"fail-once").touch()
        assert change(ticket,1,0)==b"\x03"
        assert not held.exists() and installed.read_text()=="1"
        (state/"interrupt").touch()
        assert change(ticket,1,0)==b""
        assert child.wait(timeout=5)==39 and held.exists()
        (state/"interrupt").unlink()
        start()
        assert not held.exists() and installed.read_text()=="1"
        assert read(ticket)==b"\x01"
        ticket=login()
        assert read(ticket)==bytes(8)+b"\x01\x01"
        assert change(ticket,1,0)==b"\x00"
        assert call(b"\x01\x04"+ticket)==b"\x00" and read(ticket)==b"\x01"
        ticket=login()
        db.chmod(0o644)
        assert read(ticket)==b"\x04" and held.exists()
        db.chmod(0o600)
        assert read(ticket)==b"\x04"
        stopped(1)
        start()
        ticket=login()
        db.rename(state/"prior")
        db.write_bytes((state/"prior").read_bytes())
        db.chmod(0o600)
        assert change(ticket,2,1)==b"\x04" and held.exists()
        stopped(1)
        (state/"prior").replace(db)
        start()
        ticket=login()
        original=verifier.read_bytes()
        verifier.write_bytes(secrets.token_bytes(len(original)))
        assert read(ticket)==b"\x04" and held.exists()
        verifier.write_bytes(original)
        assert read(ticket)==b"\x04"
        stopped(1)
        start()
        ticket=login()
        assert read(ticket)==bytes(8)+b"\x02\x00"
        (state/"expose-on-install").touch()
        assert change(ticket,2,1)==b"\x04" and held.exists()
        stopped(1)
        db.chmod(0o600)
        start()
        assert read(ticket)==b"\x01" and not held.exists()
        ticket=login()
        assert read(ticket)==bytes(8)+b"\x03\x01"
        assert change(ticket,3,0)==b"\x00"
        stopped(0)
        print("PASS private mode socket, interrupted apply, stale sessions and state replacement")
    finally:
        if child and child.poll() is None:
            child.kill()
            child.wait()
