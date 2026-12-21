import hashlib
import os
from pathlib import Path
import secrets
import sqlite3
import subprocess
import sys
import time

import worker
from first_run import FirstRun
from login_window import login_window

folder = Path(sys.argv[1])
password = secrets.token_hex(20).encode()
state = folder / "state"
cmd = [worker.BINARY, "bootstrap", folder]


def refused():
    p = subprocess.run(cmd, input=password, capture_output=True, timeout=10)
    assert p.returncode == 1 and not p.stderr


with FirstRun(folder) as setup:
    assert (folder / "setup.code").stat().st_mode & 0o777 == 0o600
    for _ in range(5):
        assert setup.submit(dict(code="incorrect", password="no"))[0] == 403
    assert setup.submit(dict(code=setup.code, password=password.decode()))[0] == 410
with FirstRun(folder) as setup:
    setup.deadline = time.monotonic()-1
    assert setup.submit(dict(code=setup.code, password=password.decode()))[0] == 410
assert not state.exists()
with subprocess.Popen(cmd, stdin=subprocess.PIPE) as child:
    limit = time.monotonic()+5
    while not list(folder.glob(".first-run.*")):
        if child.poll() is not None or time.monotonic() > limit:
            child.kill()
            raise AssertionError("staging directory not created")
        time.sleep(.01)
    refused()
    child.kill()
    child.wait(timeout=5)
assert not state.exists()
assert subprocess.run(cmd, input=b"short", timeout=5).returncode == 1
assert not state.exists()
for name in ("billing.db", "admin.verifier"):
    legacy = folder / name
    legacy.write_bytes(b"preserve")
    refused()
    assert legacy.read_bytes() == b"preserve"
    legacy.unlink()
state.symlink_to(folder / "absent")
refused()
state.unlink()

subprocess.run(cmd, input=password, check=True, timeout=10)
assert state.stat().st_mode & 0o777 == 0o700
assert (state / "admin.verifier").stat().st_mode & 0o777 == 0o600
db = state / "billing.db"
with sqlite3.connect(db.as_uri()+"?mode=ro", uri=True) as conn:
    assert conn.execute("pragma user_version").fetchone() == (2,)
    assert conn.execute("pragma integrity_check").fetchone() == ("ok",)
    for table in ["customer", "ledger", "audit", "device"]:
        assert conn.execute("SELECT count(*) FROM "+table).fetchone() == (0,)
before = hashlib.sha256(db.read_bytes()).digest()
refused()
with worker.start(state) as sock:
    deadline = sock.gettimeout()
    with login_window(sock):
        rc, session = worker.exchange(sock, b"\x01\x01"+password, 64)
    assert sock.gettimeout() == deadline == 5
    assert rc == 0
    assert worker.read_record(sock, "/api/customers", {"after":"0"}, session) == (200, None)
worker.credentials(state, secrets.token_hex(20).encode(), "recover")
assert before == hashlib.sha256(db.read_bytes()).digest()
print("PASS setup expiry, lock, killed writer, legacy protection, empty v2 and recovery")
