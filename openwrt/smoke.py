"""Run the SDK-built worker with target libraries and synthetic state only."""
from pathlib import Path
import secrets
import sqlite3
import subprocess
import sys

binary, root, lab = map(Path, sys.argv[1:])
def invoke(action, directory, success=True):
    result = subprocess.run(["qemu-aarch64", "-L", root, binary, action, directory],
                            input=secrets.token_hex(24).encode(), timeout=60)
    assert result.returncode == (0 if success else 1), (action, result.returncode)

invoke("bootstrap", lab)
state = lab / "state"
db = state / "billing.db"
with sqlite3.connect(db.as_uri()+"?mode=ro", uri=True) as conn:
    assert conn.execute("PRAGMA user_version").fetchone() == (2,)
    assert conn.execute("PRAGMA integrity_check").fetchone() == ("ok",)
    assert conn.execute("SELECT count(*) FROM customer").fetchone() == (0,)
before = db.read_bytes()
invoke("bootstrap", lab, False)
invoke("recover", state)
assert before == db.read_bytes()
print("PASS AArch64 musl bootstrap, integrity, overwrite refusal and recovery")
