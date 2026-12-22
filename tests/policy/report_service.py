"""Run the isolated service as the runner user, with a fresh private verifier."""
import datetime
import hashlib
import json
import os
from pathlib import Path
import secrets
import socket
import sqlite3
import subprocess
import sys
import time

from usage import read_usage, read_billing
from worker import Service, read_record

folder, check, worker = map(Path, sys.argv[1:4])
state = folder / "state"
runtime = folder / "run"
ledger = state / "usage.db"
endpoint = runtime / "control.sock"
secret = secrets.token_hex(24).encode()
big = 9007199254740993
assert os.geteuid() and os.getegid()
subprocess.run([check, state], input=secret, timeout=90, check=True)
base = dict(kind="devices", owner="1", device="0", period=0, offset=-1, next="")
for patch in (dict(owner="01"), dict(owner="0"), dict(device="1"), dict(period=True),
              dict(offset=1), dict(offset=-30001), dict(next="00"), dict(next="G"*32),
              dict(kind="other"), dict(owner=str(2**63)), dict(unexpected=1)):
    try:
        read_usage(None, dict(base, **patch), bytes(64))
    except ValueError:
        continue
    raise AssertionError("invalid request accepted")
def upgrade(expected):
    result = subprocess.run([worker, "--upgrade-usage", state], timeout=15)
    assert result.returncode == expected and not endpoint.exists()


def rows():
    with sqlite3.connect(ledger) as db:
        data = [db.execute("SELECT * FROM " + table + " ORDER BY device").fetchall()
                for table in ("usage_daily", "usage_cursor", "usage_source",
                              "usage_retired", "usage_pending")]
    db.close()
    return data


# Exercise the offline command on a populated unversioned scheduler ledger.
with sqlite3.connect(ledger) as db:
    db.executescript("PRAGMA application_id=0; PRAGMA user_version=0;")
db.close()
original = rows()
assert len(original[0]) == 8 and len(original[1]) == len(original[2]) == 7
upgrade(0)
current = ledger.read_bytes()
upgrade(0)
assert rows() == original and ledger.read_bytes() == current
for sql in ("PRAGMA user_version=2", "PRAGMA application_id=7",
            "DROP INDEX usage_by_customer", "ALTER TABLE usage_daily ADD COLUMN fake INTEGER",
            "PRAGMA user_version=0; PRAGMA application_id=0; DROP TABLE usage_pending"):
    with sqlite3.connect(ledger) as db:
        db.executescript(sql)
    db.close()
    damaged = ledger.read_bytes()
    upgrade(1)
    assert ledger.read_bytes() == damaged
    ledger.write_bytes(current)
ledger.unlink()
upgrade(1)
assert not ledger.exists()
ledger.touch(mode=0o600)
ledger.write_bytes(current)
print("PASS transactional usage migration, preserved scheduler rows and refused unknown schemas")

# Match the real worker clock without exposing a clock override in the protocol.
zone = datetime.timezone(datetime.timedelta(hours=6))
today = datetime.datetime.now(zone).date()
yesterday = today - datetime.timedelta(days=1)
end = int(datetime.datetime.combine(yesterday + datetime.timedelta(days=1),
                                   datetime.time(), zone).timestamp())
with sqlite3.connect(ledger) as db:
    for table in ("usage_daily", "usage_cursor"):
        db.execute(f"UPDATE {table} SET day=?", (int(yesterday.strftime("%Y%m%d")),))
    db.execute("UPDATE usage_source SET stamp=?", (end,))
db.close()
client = Service(folder)
command = [worker, state, runtime]


def hashes():
    return [hashlib.sha256((state / f).read_bytes()).digest()
            for f in ("usage.db", "billing.db", "admin.verifier")]


def launch():
    p = subprocess.Popen(command, stdin=subprocess.DEVNULL)
    try:
        until = time.monotonic()+15
        while p.poll() is None and time.monotonic()<until:
            if client.exchange(b"\x01\x05", 190) == (4, b""):
                return p
            time.sleep(.05)
        raise AssertionError("report service did not start")
    except BaseException:
        p.kill()
        p.wait()
        raise


def stop(p):
    p.terminate()
    assert p.wait(timeout=10)==0


def login():
    rc, ticket = client.exchange(b"\x01\x01"+secret, 64)
    assert not rc and len(ticket)==64
    return ticket


def read(ticket, status=200, **patch):
    code, result = read_usage(client, dict(base, **patch), ticket)
    assert code == status, (code, status)
    if code != 200:
        assert result == {}
    return result


before = hashes()
subprocess.run([folder.parent / "paired-fixture"], cwd=state, check=True, timeout=15)
assert before == hashes()
print("PASS fixed paired snapshot and unchanged primary stores")
if sys.argv[4] == "--core":
    print("PASS direct handler and adapter input checks only")
    sys.exit(0)


ledger.chmod(0o644)
assert subprocess.run(command, timeout=15).returncode==1 and not endpoint.exists()
ledger.chmod(0o600)
saved = state / "saved"
ledger.rename(saved)
p = launch()
try:
    ticket = login()
    read(ticket,503)
    assert read_record(client, "/api/customers", {"after":"0"}, ticket)[1]["id"] == "1"
    assert not ledger.exists()
    history = dict(owner="1", before="0")
    assert read_billing(client, history, ticket)[1]["credit"] == "125"
    billing = state / "billing.db"
    billing.chmod(0o644)
    try:
        assert read_billing(client, history, ticket) == (503, {})
    finally:
        billing.chmod(0o600)
    assert read_billing(client, history, ticket) == (503, {})
    print("PASS billing permissions revoke service until verified restart")
finally:
    stop(p)
print("PASS missing usage store keeps directory available without inventing traffic")
ledger.symlink_to(saved)
assert subprocess.run(command, timeout=15).returncode==1 and not endpoint.exists()
ledger.unlink()
ledger.touch(mode=0o600)
assert subprocess.run(command, timeout=15).returncode==1 and not endpoint.exists()
saved.replace(ledger)
p = launch()
try:
    assert subprocess.run([worker, "--upgrade-usage", state], timeout=15).returncode == 1
    assert endpoint.is_socket() and endpoint.stat().st_mode & 0o777 == 0o600
    assert client.exchange(b"\x01\x01"+secrets.token_hex(24).encode(), 64)==(2,b"")
    read(bytes(64),403)
    ticket = login()
    from paired_socket import verify as verify_pair
    ticket, restart_handle = verify_pair(state, client, login, ticket, big, yesterday)
    stop(p)
    p = launch()
    assert client.exchange(bytes([1,31])+ticket+restart_handle,1)==(2,b"")
    ticket=login()
    assert client.exchange(bytes([1,31])+ticket+restart_handle,1)==(4,b"")
    print("PASS paired report worker restart revokes session and handle")
    for pos in (0,32):
        invalid = bytearray(ticket)
        invalid[pos] ^= 1
        read(bytes(invalid),403)
    with socket.socket(socket.AF_UNIX, socket.SOCK_SEQPACKET) as sock:
        sock.settimeout(4)
        sock.connect(str(endpoint))
        sock.sendall(b"\x01\x05"+bytes(257))
        assert sock.recv(512)==b""
    read(ticket,404,owner="2")
    read(ticket,404,owner=str(big),kind="chart",device=str(big))
    first = read(ticket)
    assert first["summary"]["up"]==str(big+21)
    assert first["summary"]["total"]==str(big+91)
    assert len(first["next"])==32
    for mismatch in (dict(period=1),dict(offset=0),dict(owner=str(big)),dict(kind="chart")):
        read(ticket,400,next=first["next"],**mismatch)
    second = read(ticket,next=first["next"])
    read(ticket,400,next=first["next"])
    last = read(ticket,next=second["next"])
    assert not last["next"]
    ids = [row["id"] for page in (first,second,last) for row in page["rows"]]
    assert ids==list(map(str,[1,2,3,4,5,6,big]))
    assert str(big) in json.dumps(last)
    day = read(ticket,kind="chart",device=str(big))
    assert day["summary"]["up"]==str(big) and len(day["rows"])==1
    month_end = today.replace(day=1) - datetime.timedelta(days=1)
    for mode, length in ((1,7),(2,month_end.day),(3,12)):
        data = read(ticket,kind="chart",period=mode)
        rows = data["rows"]
        while data["next"]:
            assert len(rows)<31
            data = read(ticket,kind="chart",period=mode,next=data["next"])
            rows += data["rows"]
        assert [int(x["id"]) for x in rows]==list(range(1,len(rows)+1))
        assert len(rows)==length, (mode, length, len(rows))
        if mode == 2:
            for i, row in enumerate(rows, 1):
                key = int(month_end.replace(day=i).strftime("%Y%m%d"))
                assert row["usage"]["first"] == row["usage"]["last"] == key
    old = read(ticket)["next"]
    assert client.exchange(b"\x01\x02"+ticket,0)==(0,b"")
    read(ticket,403,next=old)
    ticket = login()
    read(ticket,400,next=old)
    old = read(ticket)["next"]
    ledger.rename(saved)
    try:
        ledger.touch(mode=0o600)
        read(ticket,503,next=old)
        assert read_record(client, "/api/customers", {"after":"0"}, ticket)[1]["id"] == "1"
    finally:
        saved.replace(ledger)
    read(ticket,503)
    print("PASS replaced usage ledger invalidates reports until a verified restart")
finally:
    stop(p)
p = launch()
try:
    read(ticket,403,next=old)
    fresh = login()
    read(fresh,400,next=old)
    assert read(fresh)["summary"]==first["summary"]
    assert read_billing(client, history, fresh)[1]["revision"] == "4"
    billing.rename(saved)
    try:
        billing.touch(mode=0o600)
        assert read_billing(client, history, fresh) == (503, {})
    finally:
        saved.replace(billing)
    read(fresh,503)
    print("PASS replaced billing store disables all authenticated reads")
finally:
    stop(p)
p = launch()
try:
    assert read_billing(client, history, fresh) == (403, {})
    assert read_billing(client, history, login())[1]["revision"] == "4"
    if sys.argv[4] == "--browser":
        from report_browser import verify
        verify(folder, secret, base, big)
        verify(folder, secret, base, big, native=True)
finally:
    stop(p)
if sys.argv[4] == "--browser":
    from payment_browser import verify as check_payments
    for native in (False, True):
        check_payments(folder, secret, native)
else:
    from payment_socket import verify as verify_payments
    verify_payments(folder, client, secret)
assert not endpoint.exists() and before==hashes()
print("PASS private report socket, exact 64-bit JSON, cursor isolation, logout, restart and unchanged files")

# After the byte-for-byte primary checks, deliberately change the disposable
# fixture through a separate SQLite connection while a review is outstanding.
p=launch()
try:
    auth=login()
    rc,preview=client.exchange(bytes([1,33])+auth+b"\x02",92)
    assert not rc
    with sqlite3.connect(ledger) as conn:
        conn.execute("UPDATE usage_daily SET up=up+1 WHERE device IN (0,1)")
    conn.close()
    assert client.exchange(bytes([1,34])+auth+preview[:16],1)==(4,b"")
    rc,updated=client.exchange(bytes([1,33])+auth+b"\x02",92)
    assert not rc and int.from_bytes(updated[60:68],"big")==big+22
    assert client.exchange(bytes([1,2])+auth,0)==(0,b"")
    assert client.exchange(bytes([1,34])+login()+updated[:16],1)==(4,b"")
    print("PASS stale traffic impact after external SQLite commit and logout")
finally:
    stop(p)
