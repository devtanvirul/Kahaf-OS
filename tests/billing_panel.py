"""Packaged writer and listener on separate management and customer links.

Runs as root in an empty network namespace. Services and Chrome run as the
unprivileged caller. All records are synthetic and removed afterwards.
"""
from datetime import date, timedelta
import hashlib
import os
from pathlib import Path
import re
import secrets
import shutil
import signal
import socket
import sqlite3
import subprocess
import sys
import threading
import time
import unicodedata

if sys.argv[1] == "browse":  # Child in the management peer.
    from playwright.sync_api import sync_playwright, expect
    import billing_flow
    root, origin, secret, step = Path(sys.argv[2]), *sys.argv[3:]
    with sync_playwright() as pw, billing_flow.chrome(pw, root / "tls/server.crt", sandbox=False) as browser:
        page = browser.new_page(viewport={"width": 360, "height": 780})
        page.set_default_timeout(10000)
        expect.set_options(timeout=10000)
        errors = []
        page.on("pageerror", lambda e: errors.append(str(e)))
        getattr(billing_flow, step)(page, origin, Path(secret).read_text())
        assert not errors, errors
    sys.exit()

build, uid, gid = Path(sys.argv[1]), int(sys.argv[2]), int(sys.argv[3])
if socket.if_nameindex() != [(1, "lo")] or os.readlink("/proc/self/ns/net") == sys.argv[4]:
    raise RuntimeError("Expected an empty disposable network namespace")
# A root caller still needs an unprivileged service account.
uid, gid = uid or 65534, gid or 65534
lab = build / "lab"
os.chown(lab, uid, gid)
home = build / "home"
home.mkdir()
os.chown(home, uid, gid)
env = {**os.environ, "HOME": str(home), "TZ": "BDT-6", "ASAN_OPTIONS": "detect_leaks=1",
       "KAHAF_FILL": str(build / "fill"), "KAHAF_RUNTIME": str(lab / "run")}
user = dict(user=uid, group=gid, extra_groups=[], env=env)
password = secrets.token_hex(16)
address = "10.23.1.1"
runtime, state, db = lab / "run", lab / "state", lab / "state/billing.db"
control = runtime / "control.sock"
links = ("management", "customer", "absent0")


def ip(*args, ns=None):
    enter = ["nsenter", "-t", str(ns.pid), "-n"] if ns else []
    subprocess.run([*enter, "ip", *args], check=True, timeout=5)


def peer(name, i):
    """One IPv4 link. tests/interfaces.py covers both address families."""
    ns = subprocess.Popen(["unshare", "--net", "sh", "-c", "echo ready; exec sleep 1800"],
                          stdout=subprocess.PIPE)
    processes.append(ns)
    assert ns.stdout.readline() == b"ready\n"
    port = name
    if i == 2:
        # As on the router: a bridge with one socket and one radio.
        port = "lan3"
        ip("link", "add", name, "type", "bridge")
        ip("link", "add", "phy0-ap0", "type", "veth", "peer", "name", "air")
        ip("link", "set", "phy0-ap0", "master", name, "up")
    ip("link", "add", port, "type", "veth", "peer", "name", "uplink", "netns", str(ns.pid))
    if port != name:
        ip("link", "set", port, "master", name, "up")
    ip("addr", "add", f"10.23.{i}.1/24", "dev", name)
    ip("link", "set", name, "up")
    ip("link", "set", "lo", "up", ns=ns)
    ip("addr", "add", f"10.23.{i}.2/24", "dev", "uplink", ns=ns)
    ip("link", "set", "uplink", "up", ns=ns)
    if i == 2:
        ip("route", "add", address, "via", "10.23.2.1", ns=ns)
    return ns


def connects(ns, port):
    code = ("import socket,sys\ns=socket.socket()\ns.settimeout(1)\n"
            "sys.exit(s.connect_ex((sys.argv[1],int(sys.argv[2])))!=0)")
    return subprocess.run(["nsenter", "-t", str(ns.pid), "-n", sys.executable, "-c", code,
                           address, str(port)], timeout=5).returncode == 0


def run(*args, **kw):
    return subprocess.run(args, timeout=40, **user, **kw)


def ask(frame):
    """Open the private socket as the service user in a child process."""
    code = ("import socket,sys\ns=socket.socket(socket.AF_UNIX,socket.SOCK_SEQPACKET)\ns.settimeout(10)\n"
            "s.connect(sys.argv[1])\ns.sendall(bytes.fromhex(sys.stdin.read()))\nprint(s.recv(8192).hex())")
    out = run(sys.executable, "-c", code, control, input=frame.hex().encode(), capture_output=True)
    return bytes.fromhex(out.stdout.decode()) if not out.returncode else None


def start(program, store=None):
    worker = subprocess.Popen([build / program, "service", store or state, runtime, *links], stdin=subprocess.DEVNULL, **user)
    until = time.monotonic() + 15
    while ask(b"\x01\x03" + bytes(72)) != b"\x02":
        assert worker.poll() is None and time.monotonic() < until, program
        time.sleep(.05)
    return worker


def listen(program):
    server = subprocess.Popen([build / program, "management", "customer", address], **user)
    time.sleep(.3)
    assert server.poll() is None, program
    return server


def stop(process, code):
    process.terminate()
    assert process.wait(timeout=10) == code, process.returncode


def browse(step):
    subprocess.run(["nsenter", "-t", str(admin.pid), "-n", "setpriv",
                    f"--reuid={uid}", f"--regid={gid}", "--clear-groups", sys.executable, __file__, "browse", lab,
                    f"https://{address}:8443", home / "password", step], check=True, timeout=120, env=env)
    # Every step is followed by a fresh proof that the customer link stays closed.
    assert connects(admin, 8443) and not connects(customer, 8443)


def wire(step):
    subprocess.run(["nsenter", "-t", str(admin.pid), "-n", "setpriv", f"--reuid={uid}", f"--regid={gid}", "--clear-groups",
                    sys.executable, Path(__file__).with_name("wire.py"), step, f"https://{address}:8443", home / "password"],
                   check=True, timeout=120, env=env)


def login():
    reply = ask(b"\x01\x01" + password.encode())
    assert reply[0] == 0 and len(reply) == 65
    return reply[1:]


def trusted():
    """The keys of devices that stay signed in: 74 gives one out, 75 takes one and renews it."""
    ticket = login()
    first = ask(b"\x01\x4a" + ticket + b"\1")
    assert first[0] == 0 and len(first) == 57
    again = ask(b"\x01\x4b" + first[1:])
    assert again[0] == 0 and len(again) == 121 and again[65:] != first[1:]
    # The new session replaces the old one, and both keys go on.
    assert ask(b"\x01\x4a" + ticket + b"\1") == b"\2"
    assert ask(b"\x01\x4b" + first[1:])[0] == 0
    last = ask(b"\x01\x4b" + again[65:])
    assert last[0] == 0 and ask(b"\x01\x4a" + last[1:65] + b"\1")[0] == 0
    for at in (0, 7, 8, 23, 24, 55):
        assert ask(b"\x01\x4b" + bytes(v ^ (i == at) for i, v in enumerate(first[1:]))) == b"\2", at
    assert ask(b"\x01\x4b" + first[1:-1]) == b"\4" and ask(b"\x01\x4a" + last[1:65] + b"\2") == b"\4"
    assert ask(b"\x01\x4a" + bytes(64) + b"\1") == b"\2"
    assert ask(b"\x01\x68"+last[1:65]+b"\1")==b"\0\1"
    another=login()
    assert ask(b"\x01\x68"+last[1:65]+b"\0")==b"\0\1"
    assert ask(b"\x01\x68"+another[:32]+last[33:65]+b"\2")==b"\2"
    assert ask(b"\x01\x68"+last[1:65]+b"\2")==b"\0\0"
    for old in (another,last[1:65]):
        assert ask(b"\x01\x68"+old+b"\0")==b"\2"
    assert ask(b"\x01\x4b"+first[1:])==b"\2"
    print("PASS trusted devices, opt-in simultaneous sessions and global revocation")


def disturbers():
    """Other routers on the customer network, as ports/main.c reports them."""
    file, ticket = runtime / "ports.state", login()

    def report(mode, *rows, beat=0, user=uid):
        now = int(time.clock_gettime(time.CLOCK_BOOTTIME))
        text = b"KPORTS1\0" + (now + beat).to_bytes(8, sys.byteorder) + mode.to_bytes(4, sys.byteorder) + len(rows).to_bytes(4, sys.byteorder)
        for age, mac, kind, via, address, port in rows:
            text += (now - age).to_bytes(8, sys.byteorder, signed=True) + bytes.fromhex(mac) + bytes([kind, via]) + socket.inet_aton(address) + port.ljust(20, b"\0")
        file.unlink(missing_ok=True)
        file.write_bytes(text.ljust(344, b"\0"))
        file.chmod(0o600)
        os.chown(file, user, gid)
    off, request = bytes(251), b"\x01\x48" + ticket + b"\1"
    assert ask(request) == off and ask(request[:-1]) == ask(request[:-1] + b"\2") == b"\4" and ask(b"\x01\x48" + bytes(64) + b"\1") == b"\2"
    server = (3, "020000000050", 1, 1, "192.168.0.50", b"lan2")
    report(1, server)
    r = ask(request)
    assert len(r) == 251 and r[:17] == b"\0\1\1\1\1" + bytes.fromhex("020000000050") + bytes([192, 168, 0, 50]) + bytes(2), r
    assert r[17] == 0 and 3 <= r[18] < 9 and r[19:].rstrip(b"\0") == b"lan2", r
    for bad in ({"beat": -60}, {"beat": 60}, {"user": 0}):
        report(1, server, **bad)
        assert ask(request) == off, bad
    report(1)
    browse("undisturbed")
    report(1, server, (7300, "020000000051", 2, 2, "0.0.0.0", b"phy0-ap1"), (600, "020000000052", 3, 1, "10.66.0.1", b"lan3"))
    browse("disturbed")
    report(2, server)
    browse("disturbance_watched")
    report(3)
    browse("disturbance_failed")
    file.unlink()
    print("PASS other routers on the customer network: private, fresh and complete")


def transfers():
    """Private protocol rules that a normal browser never exercises."""
    phrase = b"synthetic passphrase"
    imported = (state / "imported/ledger.db").read_bytes()
    live = db.read_bytes()
    staging = state / "import-part"

    def n32(value):
        return value.to_bytes(4, "big")

    def export(ticket):
        reply = ask(b"\x01\x24" + ticket + b"\x01" + phrase)
        assert reply[0] == 0 and len(reply) == 57
        return reply[1:17], reply[17:]

    def begin(ticket, header, replace=1):
        reply = ask(b"\x01\x26" + ticket + header + bytes([replace]) + phrase)
        assert reply[0] or (len(reply) == 17 and staging.is_dir())
        return reply[1:] or reply

    def untouched():
        assert not staging.exists() and not (state / "import-new").exists()
        assert (state / "imported/ledger.db").read_bytes() == imported and db.read_bytes() == live

    def spawn():
        worker = start("billing")
        processes.append(worker)
        return worker

    # A lost clock status after a restart pauses changes but not reads.
    status.write_text(unset)
    writer = spawn()
    ticket = login()
    assert ask(b"\x01\x29" + ticket)[:2] == b"\x00\x01"
    for op in (8, 9, 10, 14, 15, 17, 19, 21, 23, 24, 49, 50, 51, 52):
        assert ask(bytes([1, op]) + ticket + bytes(24)) == b"\x06", op
        assert ask(bytes([1, op]) + bytes(88)) != b"\x06", op
    for op in (3, 16, 18, 20):
        assert ask(bytes([1, op]) + ticket + (0 if op == 3 else 1).to_bytes(8, "big"))[0] == 0, op
    status.write_text(disciplined)
    assert ask(b"\x01\x29" + ticket)[:2] == b"\x00\x00"
    status.write_text(unset)  # An outage later must not lock the owner out.
    assert ask(b"\x01\x29" + ticket)[:2] == b"\x00\x00"
    status.write_text(disciplined)

    handle, header = export(ticket)
    count = -(-int.from_bytes(header[8:16], "big") // 4096)
    assert ask(b"\x01\x25" + ticket + bytes(16) + n32(0)) == b"\x04"
    parts = [ask(b"\x01\x25" + ticket + handle + n32(i)) for i in range(count)]
    assert all(p[0] == 0 and len(p) == 4113 for p in parts)
    assert ask(b"\x01\x25" + ticket + handle + n32(count)) == b"\x04"
    put = b"\x01\x27"
    # Out of order, repeated and foreign parts each end the whole transfer.
    handle, _ = export(ticket)
    assert ask(b"\x01\x25" + ticket + handle + n32(1)) == b"\x04"
    assert ask(b"\x01\x25" + ticket + handle + n32(0)) == b"\x04"
    assert begin(ticket, header, 0) == b"\x04"
    untouched()
    for sent, number in ((parts[1][1:], 1), (parts[1][1:], 0), (parts[0][1:-1], 0)):
        handle = begin(ticket, header)
        assert ask(put + ticket + handle + n32(number) + sent) == b"\x04"
        assert ask(put + ticket + handle + n32(0) + parts[0][1:]) == b"\x04"
        untouched()
    # One transfer at a time. A new start and a new sign-in drop the old one.
    handle = begin(ticket, header)
    export(ticket)
    untouched()
    assert ask(put + ticket + handle + n32(0) + parts[0][1:]) == b"\x04"
    handle = begin(ticket, header)
    assert ask(put + ticket + handle + n32(0) + parts[0][1:]) == b"\x00\x00"
    old, ticket = ticket, login()
    untouched()
    assert ask(put + old + handle + n32(1) + parts[1][1:]) == b"\x02"
    assert ask(put + ticket + handle + n32(1) + parts[1][1:]) == b"\x04"
    handle = begin(ticket, header)
    assert ask(b"\x01\x28" + ticket + handle) == b"\x00\x01"
    untouched()
    # An abandoned upload expires without another request.
    begin(ticket, header)
    until = time.monotonic() + 30
    while staging.exists():
        assert time.monotonic() < until
        time.sleep(.2)
    untouched()
    # A killed writer leaves staging behind. The next start removes it.
    handle = begin(ticket, header)
    assert ask(put + ticket + handle + n32(0) + parts[0][1:]) == b"\x00\x00"
    writer.kill()
    writer.wait(timeout=10)
    assert staging.is_dir()
    writer = spawn()
    untouched()
    ticket = login()
    handle = begin(ticket, header)
    for i, part in enumerate(parts):
        assert ask(put + ticket + handle + n32(i) + part[1:]) == bytes([0, i == count - 1])
    assert not staging.exists() and db.read_bytes() == live
    stop(writer, 0)
    print("PASS transfer order, sessions, expiry, crash cleanup and clock refusals")


def full_storage():
    """No room for a journal: changes are refused, and the writer lives on."""
    small = home / "small"
    small.mkdir()
    subprocess.run(["mount", "-t", "tmpfs", "-o", f"size=2m,mode=700,uid={uid},gid={gid}", "tmpfs", small], check=True)
    try:
        run("cp", "-a", state, small / "state", check=True)
        # A store with many devices also proves the pages of the device list.
        with sqlite3.connect(small / "state/billing.db") as conn:
            own = conn.execute("SELECT min(id) FROM customer").fetchone()[0]
            conn.executemany("INSERT INTO device(owner,mac) VALUES(?,?)", [(own, f"0A00000000{i:02X}") for i in range(100)])
            macs = [m for m, in conn.execute("SELECT mac FROM device WHERE mac IS NOT NULL ORDER BY mac")]
        conn.close()
        writer = start("billing", small / "state")
        processes.append(writer)
        ticket, kept = login(), (small / "state/billing.db").read_bytes()
        shown, after = [], bytes(6)
        while True:
            page = ask(b"\x01\x3e" + ticket + after)
            assert len(page) == 1059 and page[0] == 0 and page[2] <= 48
            shown += [page[3 + 22 * i:9 + 22 * i].hex().upper() for i in range(page[2])]
            if page[2] < 48:
                break
            after = bytes.fromhex(shown[-1])
        assert shown == macs and len(macs) >= 100
        changes = (9, 10, 14, 15, 17, 19, 21, 23, 24)
        for op in changes:
            assert ask(bytes([1, op]) + ticket + bytes(24)) != b"\x07", op
        free = lambda: os.statvfs(small).f_bavail * os.statvfs(small).f_frsize
        assert free() > 256 * 1024
        with open(small / "ballast", "wb") as ballast:
            ballast.write(bytes(free() - 200 * 1024))
        assert 0 < free() < 256 * 1024
        for op in changes:
            assert ask(bytes([1, op]) + ticket + bytes(24)) == b"\x07", op
            assert ask(bytes([1, op]) + bytes(88)) != b"\x07", op
        for op in (3, 16, 18, 20):
            assert ask(bytes([1, op]) + ticket + (0 if op == 3 else 1).to_bytes(8, "big"))[0] == 0, op
        # The way out stays open.
        for op in (49, 50, 51, 52):
            assert ask(bytes([1, op]) + ticket + bytes(24)) == b"\x04", op
        (small / "ballast").unlink()
        assert ask(bytes([1, 14]) + ticket + bytes(24)) != b"\x07" and writer.poll() is None
        stop(writer, 0)
        assert (small / "state/billing.db").read_bytes() == kept
    finally:
        subprocess.run(["umount", "-l", small], check=True)
    print("PASS full storage: changes refused with the reason, reads and deletions stay open")


def deletions():
    """Selection bounds and one-time approval, without changing a record."""
    def n(value, size=8):
        return value.to_bytes(size, "big")

    live, copies = db.read_bytes(), sorted(p.name for p in state.iterdir())
    ticket = login()
    pick, until, close, confirm = (bytes([1, op]) for op in range(49, 53))
    one = n(1) + n(1)
    today = int.from_bytes(ask(b"\x01\x29" + ticket)[2:6], "big")
    for frame in (pick + ticket, pick + ticket + one[:-1], pick + ticket + one + one,
                  pick + ticket + b"".join(n(1) + n(i) for i in range(1, 52)), pick + ticket + n(1) + n(2),
                  pick + ticket + bytes([128]) + bytes(15), until + ticket + n(0) + n(today + 1, 4),
                  until + ticket + n(0) + b"\xff" * 4, close + ticket + n(1) + n(99), close + ticket + one + one[:-1],
                  close + ticket + one + one, close + ticket + b"".join(n(i) + n(1) for i in range(1, 52)), close + ticket + n(7) + n(1),
                  confirm + ticket + bytes(16), confirm + ticket + bytes(15), bytes([1, 53]) + ticket + bytes(16)):
        assert ask(frame) == b"\x04", frame[1]
    reply = ask(pick + ticket + one)
    assert len(reply) == 70 and reply[0] == 0 and reply[1:17] != bytes(16)
    # Count, reversed, kept, added, customers, then a zero effective total.
    assert [int.from_bytes(reply[i:i+4], "big") for i in range(17, 37, 4)] == [1, 1, 0, 0, 1]
    assert reply[45:61] == bytes(16) and reply[61] == 1
    assert ask(confirm + ticket + bytes(16)) == b"\x04"
    newer = login()
    assert ask(confirm + ticket + reply[1:17]) == b"\x02"
    assert ask(confirm + newer + reply[1:17]) == b"\x04"
    empty = ask(until + newer + n(0) + n(20200101, 4))
    assert len(empty) == 70 and empty[:21] == bytes(21) and ask(confirm + newer + bytes(16)) == b"\x04"
    assert db.read_bytes() == live and sorted(p.name for p in state.iterdir()) == copies


def usage_cleanup(records):
    """Only the chosen days and customer go, in one step and only once."""
    def n(value, size=8):
        return value.to_bytes(size, "big")

    def rows(sql):
        with sqlite3.connect(records) as conn:
            found = conn.execute(sql).fetchall()
        conn.close()
        return found
    with sqlite3.connect(records) as conn:
        for day in (20250110, 20250111, 20250305):
            for customer, device in ((1, 1), (2, 11), (3, 12)):
                conn.executemany("INSERT INTO usage_daily VALUES(?,?,?,?,?)",
                                 [(day, customer, 0, 7 * customer, 9), (day, customer, device, 7 * customer, 9)])
        # Device 1 moved from customer 1 to customer 3 on one day.
        conn.execute("INSERT INTO usage_daily VALUES(20250111,3,1,0,0)")
        conn.executemany("INSERT INTO usage_gap VALUES(?,?)", [(1, 20250110), (1, 20250111), (11, 20250110), (1, 20250305)])
    conn.close()
    everything, kept = rows("SELECT * FROM usage_daily"), rows("SELECT * FROM usage_cursor")
    review, confirm = b"\x01\x3c", b"\x01\x3d"
    ticket = login()
    today = int.from_bytes(ask(b"\x01\x29" + ticket)[2:6], "big")
    # All customers of a period, highest first, against the rows themselves.
    ranking, back = b"\x01\x3f" + ticket, n(today // 10000 - 2025, 2)
    r = ask(ranking + b"\3" + back + n(0, 2))
    assert len(r) == 203 and r[:11] == b"\0\3\0" + n(20250101, 4) + n(20251231, 4), r
    assert [tuple(int.from_bytes(r[k + 8 * i:k + 8 * i + 8], "big") for i in range(3)) for k in (11, 35, 59)] == [
        (3, 63, 27), (2, 42, 27), (1, 21, 27)] and not any(r[83:]), r
    r = ask(ranking + b"\3" + back + n(2, 2))
    assert r[1:3] == b"\1\0" and int.from_bytes(r[11:19], "big") == 1 and not any(r[35:])
    for frame in (ranking, ranking + b"\4" + bytes(4), ranking + b"\0" + n(30001, 2) + bytes(2), ranking + bytes(6)):
        assert ask(frame) == b"\4", frame[66:]
    assert ask(b"\x01\x3f" + bytes(64) + bytes(5)) == b"\2"
    chart = b"\x01\x06" + ticket + bytes(16) + b"\3" + back
    r = ask(chart)
    assert len(r) == 191 and r[1:3] == b"\3\1" and int.from_bytes(r[32:40], "big") == 126 and int.from_bytes(r[40:48], "big") == 81, r
    assert ask(b"\x01\x05" + chart[2:]) == b"\4" and ask(chart[:81] + b"\1" + chart[82:]) == b"\4"
    assert ask(b"\x01\x06" + bytes(64) + chart[66:]) == b"\2"
    late = date.fromisoformat(str(today)) - timedelta(days=1)
    for frame in (review + ticket + n(1), review + ticket + n(2**63) + n(20250110, 4), review + ticket + n(1) + n(int(late.strftime("%Y%m%d")), 4),
                  review + ticket + n(0) + n(19991231, 4), confirm + ticket + bytes(16), confirm + ticket + bytes(15)):
        assert ask(frame) == b"\4", frame[1]
    assert ask(review + bytes(64) + n(1) + n(20250110, 4)) == b"\2" and ask(confirm + bytes(80)) == b"\2"
    empty = ask(review + ticket + n(9) + n(20250110, 4))
    assert empty == bytes(53) and ask(confirm + ticket + bytes(16)) == b"\4"
    first = review + ticket + n(1) + n(20250111, 4)
    r = ask(first)
    assert r[17:] == n(2, 4) + n(1, 4) + n(20250110, 4) + n(20250111, 4) + n(4, 4) + n(14) + n(18), r
    # The rows change behind the review, or another session answers it.
    with sqlite3.connect(records) as conn:
        conn.execute("UPDATE usage_daily SET up=up+1 WHERE day=20250110 AND customer=1")
    conn.close()
    assert ask(confirm + ticket + r[1:17]) == b"\4"
    with sqlite3.connect(records) as conn:
        conn.execute("UPDATE usage_daily SET up=up-1 WHERE day=20250110 AND customer=1")
    conn.close()
    lock = sqlite3.connect(records, isolation_level=None)
    r = ask(first)
    lock.execute("BEGIN IMMEDIATE")
    assert ask(confirm + ticket + r[1:17]) == b"\7" and rows("SELECT * FROM usage_daily") == everything
    lock.close()
    r = ask(first)
    assert ask(confirm + ticket + r[1:17]) == b"\0\3" + n(2, 4) and ask(confirm + ticket + r[1:17]) == b"\4"
    left = [row for row in everything if not (row[1] == 1 and row[0] <= 20250111)]
    # The parts of the day go with the days, and only for this customer.
    with sqlite3.connect(records.with_name("hours.db")) as conn:
        parts = conn.execute("SELECT customer FROM hour WHERE day=20250110 ORDER BY 1").fetchall()
        assert parts == [(0,), (2,)] and conn.execute("SELECT count(*) FROM hour").fetchone() == (8,)
    conn.close()
    assert rows("SELECT * FROM usage_daily") == left and rows("SELECT * FROM usage_cursor") == kept
    assert rows("SELECT * FROM usage_gap WHERE day<20260000 ORDER BY day,device") == [(11, 20250110), (1, 20250111), (1, 20250305)], rows("SELECT * FROM usage_gap")
    browse("usage_cleanup")
    assert rows("SELECT * FROM usage_daily") == [row for row in left if row[0] > 20250111]
    assert rows("SELECT * FROM usage_gap WHERE day<20260000") == [(1, 20250305)] and rows("PRAGMA integrity_check") == [("ok",)]
    print("PASS data usage cleanup: scope, stale, busy and repeated confirmation")


def usage_hours(records):
    """Two-hour parts of one day, from a store of their own."""
    def n(value, size=8):
        return value.to_bytes(size, "big")
    hours, ticket = records.with_name("hours.db"), login()

    def call(customer=0, back=1, ticket=ticket):
        r = ask(b"\x01\x43" + ticket + n(customer) + n(back, 1))
        assert len(r) in (1, 199), r
        return r
    today = date.fromisoformat(str(int.from_bytes(ask(b"\x01\x29" + ticket)[2:6], "big")))
    day = int((today - timedelta(days=1)).strftime("%Y%m%d"))
    assert call() == b"\1" and call(ticket=bytes(64)) == b"\2"
    schema = re.search(r"CREATE TABLE hour\(.*?WITHOUT ROWID", re.sub(r'" \\\n\s*"', "", (
        Path(__file__).parents[1] / "policy/hours.h").read_text()), re.S)[0]
    owner = records.stat()

    def write(rows, version=1):
        hours.unlink(missing_ok=True)
        with sqlite3.connect(hours) as conn:
            conn.execute("PRAGMA application_id=0x4b484f55")
            conn.execute(f"PRAGMA user_version={version}")
            conn.execute(schema)
            conn.executemany("INSERT INTO hour VALUES(?,?,?,?,?)", rows)
        conn.close()
        hours.chmod(0o600)
        os.chown(hours, owner.st_uid, owner.st_gid)
    # Midnight, 2 AM and 10 PM. Between them nobody counted.
    rows = [(day, 0, 0, 0, 0), (day, 0, 1, 1000, 2000), (day, 1, 0, 0, 0), (day, 11, 0, 0, 0),
            (day, 11, 1, 1234000000, 5), (day, 11, 2, 7, 8), (20250110, 3, 0, 0, 0), (20250110, 3, 1, 1, 1),
            (20250110, 3, 2, 2, 2)]
    write(rows)
    head = b"\0" + n(day, 4) + b"\x08\x03"
    assert call(1) == head + n(1000) + n(2000) + bytes(160) + n(1234000000) + n(5), call(1)
    assert call()[-16:] == n(1234000007) + n(13) and call(2)[7:-16] == bytes(176)
    assert call(9) == head + bytes(192) and call(back=2)[5:] == bytes(194)
    assert call(back=8) == call(2**63) == b"\4" and ask(b"\x01\x43" + ticket + bytes(8)) == b"\4"
    for bad in (lambda: hours.chmod(0o644), lambda: os.chown(hours, 0, 0), lambda: (hours.unlink(), hours.symlink_to(records))):
        write(rows)
        bad()
        assert call() == b"\1"
    for bad in (lambda: write(rows, 2), lambda: write([*rows, (day, 12, 1, 1, 1)]), lambda: write([*rows, (day, 3, 1, -1, 1)])):
        bad()
        assert call() == b"\4"
    write(rows)
    browse("hours")
    print("PASS usage by two-hour part: one customer or all, missing, foreign and unsafe stores")


def drive_copies():
    """How the copies for Google Drive are doing, read from the file of their service."""
    file, ticket = build / "drive-state", login()

    def call(body=b"\1", ticket=ticket):
        return ask(b"\x01\x6f" + ticket + body)
    assert call() == bytes(28)
    for text, want in (("1 1 0 1800000000 1799990000 4096\n", (1, 1, 0, 1800000000, 1799990000, 4096)),
                       ("1 0 5 1800000000 0 0\n", (1, 0, 1, 1800000000, 0, 0))):
        file.write_text(text)
        file.chmod(0o644)
        r = call()
        assert r[0] == 0 and (*r[1:4], *(int.from_bytes(r[i:i + 8], "big") for i in (4, 12, 20))) == want, r
    for text in ("", "1 1", "1 0 0 -1 0 0", "x" * 300):
        file.write_text(text)
        assert call() == bytes(28), text
    file.unlink()
    assert call(b"\2") == call(b"") == b"\4" and call(ticket=bytes(64)) == b"\2"
    print("PASS copies for Google Drive in the panel: state from their service, nothing from a broken file")


def device_totals(records):
    """Counted data of every registered device: a period, and all that is kept."""
    ticket = login()

    def call(period, back=0, after=bytes(6), ticket=ticket, extra=b""):
        r = ask(b"\x01\x6e" + ticket + bytes([period]) + back.to_bytes(2, "big") + after + extra)
        assert len(r) in (1, 1611), r
        return r

    def read(period, back=0):
        rows, after, more = {}, bytes(6), 1
        while more:
            r = call(period, back, after)
            assert r[0] == 0, r[0]
            count, more = r[1], r[2]
            assert count == 60 if more else count <= 60
            first, last, kept = (int.from_bytes(r[i:i + 4], "big") for i in (3, 7, 11))
            for i in range(count):
                row = r[15 + 26 * i:41 + 26 * i]
                assert row[:6] > after
                after = row[:6]
                rows[after.hex().upper()] = tuple(int.from_bytes(row[a:b], "big") for a, b in ((6, 10), (10, 18), (18, 26)))
            assert not any(r[15 + 26 * count:])
        return first, last, kept, rows
    before = records.read_bytes()
    with sqlite3.connect(db.as_uri() + "?mode=ro", uri=True) as billing, sqlite3.connect(records) as usage:
        devices = billing.execute("SELECT mac,owner,id FROM device WHERE mac IS NOT NULL").fetchall()
        known = {id: owner for _, owner, id in devices}
        oldest = usage.execute("SELECT min(day) FROM usage_daily").fetchone()[0]
        some = 0
        for period, back in ((0, 0), (0, 1), (1, 0), (2, 0), (2, 1), (3, 0), (4, 0)):
            first, last, kept, rows = read(period, back)
            assert kept == oldest and set(rows) == {mac for mac, _, _ in devices}
            assert first == oldest if period == 4 else first <= last
            for mac, owner, id in devices:
                want = usage.execute("SELECT count(*),coalesce(sum(up),0),coalesce(sum(down),0) FROM usage_daily WHERE customer=? AND "
                                     "device=? AND day BETWEEN ? AND ?", (owner, id, first, last)).fetchone()
                assert rows[mac] == want, (period, mac, rows[mac], want)
                some += want[0] > 0
        assert some and known
    usage.close()
    billing.close()
    assert call(5) == call(4, 1) == call(0, 30001) == call(0, extra=b"0") == b"\4" and call(0, ticket=bytes(64)) == b"\2"
    assert records.read_bytes() == before
    print("PASS data of each device: every period, everything kept, devices without a record, read only")


def link_totals():
    """The packaged worker must report exactly what this namespace's kernel reports."""
    def kernel():
        return [int((Path("/sys/class/net") / name / "statistics" / key).read_text())
                for name in links[:2] for key in ("rx_bytes", "tx_bytes")]
    reply = ask(b"\x01\x01" + password.encode())
    before = kernel()
    data = ask(b"\x01\x2b" + reply[1:])
    after = kernel()
    assert len(data) == 276 and data[0] == 0
    rows = [data[1+i*33:34+i*33] for i in range(3)]
    assert [(r[:16].rstrip(b"\0").decode(), r[16]) for r in rows] == list(zip(links, (2, 2, 4)))
    shown = [int.from_bytes(r[k:k+8], "big") for r in rows[:2] for k in (17, 25)]
    assert all(a <= b <= c for a, b, c in zip(before, shown, after)) and shown[0] > 0
    assert rows[2][17:] == b"\xff" * 16


def nearby():
    """Every device on the customer link and nothing from another network."""
    def add(address, mac, state, dev="customer"):
        ip("neigh", "replace", address, "lladdr", mac, "nud", state, "dev", dev)
    station = subprocess.check_output(["nsenter", "-t", str(customer.pid), "-n", "ip", "link", "show", "uplink"])
    station = station.split(b"link/ether ")[1][:17].decode()
    for address, mac, state in (("10.23.2.2", station, "reachable"), ("10.23.2.50", "02:ab:00:00:00:21", "reachable"),
                                ("10.23.2.51", "00:11:22:33:44:51", "stale"), ("10.23.2.52", "00:11:22:33:44:52", "reachable"),
                                ("10.23.2.53", "00:11:22:33:44:53", "stale"), ("10.23.2.54", "00:11:22:33:44:54", "failed")):
        add(address, mac, state)
    add("10.23.1.60", "00:11:22:33:44:60", "reachable", "management")
    for mac, port in (("00:11:22:33:44:52", "phy0-ap0"), ("00:11:22:33:44:51", "lan3"), ("00:11:22:33:44:55", "phy0-ap0")):
        subprocess.run(["bridge", "fdb", "replace", mac, "dev", port, "master", "static"], check=True, timeout=10)
    (build / "radio").mkdir(exist_ok=True)
    (build / "radio").chmod(0o755)
    (build / "radio/phy0-ap0").touch()
    now = int(time.time())
    (build / "leases").write_text(f"""{now + 900} 00:11:22:33:44:52 10.23.2.52 Rahim-Phone 01:00
{now + 900} 00:11:22:33:44:51 10.23.2.51 <img/src=x> *
{now + 900} 00:11:22:33:44:55 10.23.2.55 {"n" * 60} *
{now - 5} 00:11:22:33:44:56 10.23.2.56 expired *
{now + 900} 00:11:22:33:44:57 10.23.9.57 elsewhere *
{now + 900} 00:11:22:33:44:58 300.1.1.1 broken *
nonsense
""")
    (build / "leases").chmod(0o644)
    # Enough strangers for a second page. They leave again below.
    crowd = [f"10.23.2.{i}" for i in range(100, 130)]
    for i, address in enumerate(crowd):
        add(address, f"00:11:22:33:55:{i:02x}", "stale")
    ticket, rows, after, pages = login(), {}, bytes(6), 0
    while True:
        reply, pages = ask(b"\x01\x2f" + ticket + after), pages + 1
        assert len(reply) == 1611 and reply[:2] == b"\x00\x01" and reply[2] <= 24, reply
        for i in range(reply[2]):
            row = reply[3 + 67 * i:70 + 67 * i]
            assert row[:6] > after
            after = row[:6]
            rows[after.hex(":")] = (row[6], socket.inet_ntoa(row[7:11]), int.from_bytes(row[11:19], "big"),
                                    row[19:51].rstrip(b"\0").decode(), row[51], row[52:].rstrip(b"\0").decode())
        assert not any(reply[3 + 67 * reply[2]:])
        if reply[2] < 24:
            break
    assert pages == 2
    for i, address in enumerate(crowd):
        assert rows.pop(f"00:11:22:33:55:{i:02x}")[:3] == (2, address, 0)
        ip("neigh", "del", address, "dev", "customer")
    # Traffic may have moved the live station from reachable to stale.
    assert rows.pop(station)[1:] == ("10.23.2.2", 0, "", 1, "lan3")
    assert rows == {"02:ab:00:00:00:21": (1, "10.23.2.50", 1, "", 0, ""), "00:11:22:33:44:51": (2, "10.23.2.51", 0, "", 1, "lan3"),
                    "00:11:22:33:44:52": (1, "10.23.2.52", 0, "Rahim-Phone", 2, "phy0-ap0"),
                    "00:11:22:33:44:53": (2, "10.23.2.53", 0, "", 0, ""),
                    "00:11:22:33:44:55": (3, "10.23.2.55", 0, "n" * 31, 2, "phy0-ap0")}, rows
    assert ask(b"\x01\x2f" + bytes(70)) == b"\x02" and ask(b"\x01\x2f" + ticket) == b"\x04"
    seen = b"\x01\x3e" + ticket
    assert ask(b"\x01\x3e" + bytes(70)) == b"\2" and ask(seen) == b"\4" and ask(seen + b"\xff" * 6) == b"\0\1" + bytes(1057)
    r, mac = ask(seen + bytes(6)), bytes.fromhex("02ab00000021")
    assert len(r) == 1059 and r[:3] == b"\0\1\1" and r[3:9] == mac and int.from_bytes(r[9:17], "big") == 1, r
    assert int.from_bytes(r[17:21], "big") < 30 and r[21:25] == bytes(4) and not any(r[25:]), r
    # It leaves. The memory of this process stays, and the age grows.
    ip("neigh", "del", "10.23.2.50", "dev", "customer")
    time.sleep(2)
    age = int.from_bytes(ask(seen + bytes(6))[17:21], "big")
    assert 2 <= age < 60, age
    browse("away")
    add("10.23.2.50", "02:ab:00:00:00:21", "reachable")
    print("PASS nearby devices: pages, states, owners, untrusted names, other networks excluded")
    browse("nearby")
    others(add)


def others(add):
    """The owner's own network and the guest Wi-Fi, each by itself."""
    def rows(network):
        r = ask(b"\x01\x61" + login() + bytes([network]) + bytes(6))
        assert len(r) == 1611 and r[0] == 0 and not any(r[3 + 67 * r[2]:]), r
        return r[1], {r[i:i+6].hex(":"): (r[i+6], socket.inet_ntoa(r[i+7:i+11]), int.from_bytes(r[i+11:i+19], "big"),
                                          r[i+19:i+51].rstrip(b"\0").decode(), r[i+51], r[i+52:i+67].rstrip(b"\0").decode())
                      for i in range(3, 3 + 67 * r[2], 67)}
    assert rows(2) == (0, {})
    assert ask(b"\x01\x61" + bytes(71)) == b"\2"
    ticket = login()
    for bad in (b"", b"\1", bytes(7), b"\3" + bytes(6), b"\1" + bytes(7)):
        assert ask(b"\x01\x61" + ticket + bad) == b"\4", bad
    browse("no_guests")
    for args in (("br-kguest", "type", "bridge"), ("phy0-ap2", "type", "veth", "peer", "name", "air2")):
        ip("link", "add", *args)
    ip("link", "set", "phy0-ap2", "master", "br-kguest")
    for name in ("phy0-ap2", "br-kguest"):
        ip("link", "set", name, "up")
    ip("addr", "add", "10.77.0.1/24", "dev", "br-kguest")
    (build / "radio/phy0-ap2").touch()
    # A phone of a customer that is on the own network right now, and one device that left a while ago.
    add("10.23.1.61", "02:ab:00:00:00:21", "stale", "management")
    add("10.77.0.20", "00:11:22:33:44:70", "reachable", "br-kguest")
    add("10.77.0.21", "00:11:22:33:44:71", "stale", "br-kguest")
    subprocess.run(["bridge", "fdb", "replace", "00:11:22:33:44:70", "dev", "phy0-ap2", "master", "static"], check=True, timeout=10)
    # Added long ago in nearby(). On a slow machine the kernel calls it stale by now.
    add("10.23.1.60", "00:11:22:33:44:60", "reachable", "management")
    now = int(time.time())
    with (build / "leases").open("a") as f:
        f.write(f"{now + 900} 00:11:22:33:44:60 10.23.1.60 Home-Laptop *\n{now + 900} 00:11:22:33:44:70 10.77.0.20 Visitor *\n")
    ok, home = rows(1)
    assert ok == 1 and home["00:11:22:33:44:60"][:4] == (1, "10.23.1.60", 0, "Home-Laptop"), home
    assert home["02:ab:00:00:00:21"][:3] == (2, "10.23.1.61", 1) and not any(v[1].startswith(("10.23.2.", "10.77.")) for v in home.values()), home
    ok, guests = rows(2)
    assert ok == 1 and guests == {"00:11:22:33:44:70": (1, "10.77.0.20", 0, "Visitor", 2, "phy0-ap2"),
                                  "00:11:22:33:44:71": (2, "10.77.0.21", 0, "", 0, "")}, guests
    # Nothing answers for these devices, so the kernel would call them stale after about 30 seconds.
    done = threading.Event()

    def awake():
        while True:
            add("10.23.1.60", "00:11:22:33:44:60", "reachable", "management")
            add("10.77.0.20", "00:11:22:33:44:70", "reachable", "br-kguest")
            if done.wait(5):
                return
    keeper = threading.Thread(target=awake, daemon=True)
    keeper.start()
    try:
        browse("others")
    finally:
        done.set()
        keeper.join()
    ip("link", "del", "phy0-ap2")
    ip("link", "del", "br-kguest")
    ip("neigh", "del", "10.23.1.61", "dev", "management")
    print("PASS devices of the own network and of guests: apart from each other and from customers, refused requests")


class Resolver(threading.Thread):
    """Stands in for the DNS service of the router. Never asks anybody."""
    def __init__(self):
        super().__init__(daemon=True)
        self.how, self.asked = "outside", []
        self.socket = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.socket.bind(("127.0.0.1", 53))
        self.start()

    def run(self):
        while True:
            question, peer = self.socket.recvfrom(512)
            if question == b"stop":
                return
            self.asked.append(question)
            if self.how == "forged":
                # Another number, another name, then no reply bit.
                self.socket.sendto(bytes([question[0] ^ 1]) + question[1:2] + b"\x81\x80" + question[4:], peer)
                self.socket.sendto(question[:2] + b"\x81\x80" + question[4:13] + bytes([question[13] ^ 1]) + question[14:], peer)
                self.socket.sendto(question, peer)
            elif self.how != "silent":
                code = {"outside": 3, "refused": 5}[self.how]
                self.socket.sendto(question[:2] + bytes([0x81, 0x80 | code]) + question[4:], peer)

    def close(self):
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as one:
            one.sendto(b"stop", ("127.0.0.1", 53))
        self.join(5)
        self.socket.close()


def probes():
    """The internet check of the router, and the page that explains one device."""
    ticket = login()

    def check():
        begin = time.monotonic()
        r = ask(b"\x01\x44" + ticket + b"\1")
        assert len(r) == 5 and r[0] == 0 and time.monotonic() - begin < 2.5, r
        return r[1], r[2], int.from_bytes(r[3:], "big")
    assert ask(b"\x01\x44" + bytes(64) + b"\1") == b"\2" and ask(b"\x01\x44" + ticket) == ask(b"\x01\x44" + ticket + b"\2") == b"\4"
    assert check()[:2] == (0, 3)  # No route and nobody on the port.
    routes = build / "uplink-routes"
    head = "Iface\tDestination\tGateway\tFlags\tRefCnt\tUse\tMetric\tMask\tMTU\tWindow\tIRTT\n"
    routes.write_text(head + "customer\t0002170A\t00000000\t0001\t0\t0\t0\t00FFFFFF\t0\t0\t0\n")
    routes.chmod(0o644)
    resolver = Resolver()
    assert check()[:2] == (0, 1)
    routes.write_text(routes.read_text() + "wan\t00000000\t010200C0\t0003\t0\t0\t0\t00000000\t0\t0\t0\n")
    first = check()
    assert first[:2] == (1, 1) and first[2] < 1000, first
    names = {one[12:] for one in resolver.asked}
    assert len(names) == 2 and all(one[0] == 16 and one[17:] == b"\7example\3com\0\0\1\0\1" for one in names), names
    for how, answer in (("refused", 2), ("silent", 0), ("forged", 0)):
        resolver.how = how
        route, dns, took = check()
        assert (route, dns) == (1, answer) and (took >= 1400) == (answer == 0), (how, dns, took)
    resolver.how = "outside"
    browse("check")
    resolver.close()
    routes.unlink()
    print("PASS internet check of the router: route, fresh question, refused, silent and forged answers")


# Moves the boot clock of the program that it becomes, in a time namespace.
OFFSET = """
import ctypes, os, sys
libc = ctypes.CDLL(None, use_errno=True)
if libc.unshare(0x80): raise OSError(ctypes.get_errno(), "time namespace")
open("/proc/self/timens_offsets", "w").write("boottime " + sys.argv[1] + " 0")
os.execv(sys.argv[2], sys.argv[2:])
"""
WIRELESS = """config wifi-device 'radio0'
\toption type 'mac80211'
\toption band '2g'

config wifi-device 'radio1'
\toption channel '100'
\toption htmode 'HE160'
\toption txpower '23'
\toption country 'BD'
\toption band '5g'
\toption disabled '1'

config wifi-iface 'home'
\toption device 'radio0'
\toption network 'personal'
\toption mode 'ap'
\toption ssid 'Owner'
\toption encryption 'sae'
\toption key 'private owner key'

config wifi-iface
\toption device 'radio0'
\toption network 'clients'
\toption mode 'ap'
\toption ssid 'Rahim'\\''s shop'
\toption encryption 'psk2+ccmp'
\toption key 'old customer key'

config wifi-iface 'both'
\toption device 'radio0'
\tlist network 'clients'
\tlist network 'personal'
\toption mode 'ap'
\toption ssid 'Shared'

config wifi-iface 'uplink'
\toption device 'radio1'
\toption network 'clients'
\toption mode 'sta'
\toption ssid 'Uplink'

config wifi-iface 'fast'
\toption device 'radio1'
\toption network 'clients'
\toption mode 'ap'
\toption ssid 'Open 5'
\toption encryption 'none'
\toption disabled '1'

"""
NETWORK = """config interface 'personal'
\toption device 'management'

config interface 'clients'
\toption device 'customer'
\toption ipaddr '10.66.4.1'
\toption netmask '255.255.254.0'

"""
WAN = """config interface 'wan'
\toption device 'wan0'
\toption proto 'dhcp'
\toption macaddr '02:00:00:00:00:01'
\tlist dns '9.9.9.9'
\toption peerdns '0'

config interface 'wan6'
\toption device 'wan0'
\toption proto 'dhcpv6'

"""
DHCP = """config dnsmasq 'main'
\toption authoritative '1'

config dhcp 'personal'
\toption interface 'personal'
\toption start '100'
\toption limit '150'
\toption leasetime '12h'

config dhcp
\toption interface 'clients'
\toption start '20'
\toption limit '300'
\toption leasetime '2h'
\tlist dhcp_option '6,9.9.9.9'

"""


FIREWALL = """config zone
\toption name 'lan'
\tlist network 'personal'
\toption input 'ACCEPT'

config zone
\toption name 'wan'
\tlist network 'wan'
\toption input 'REJECT'

"""


def guests(base, keep, log, helper, again, option):
    """Guest Wi-Fi: four files that change, stay and return together."""
    names = ("network", "firewall", "dhcp", "wireless")
    before = {"network": NETWORK + WAN, "firewall": FIREWALL, "dhcp": DHCP, "wireless": WIRELESS}
    routes = build / "routes"
    head = "Iface\tDestination\tGateway \tFlags\tRefCnt\tUse\tMetric\tMask\t\tMTU\tWindow\tIRTT\n"
    # A default route, and one that covers the first four candidates.
    routes.write_text(head + "wan0\t00000000\t010200C0\t0003\t0\t0\t0\t00000000\t0\t0\t0\n"
                      "tun0\t00004D0A\t00000000\t0001\t0\t0\t0\t00FCFFFF\t0\t0\t0\n")

    def files():
        return {one: (base / "config" / one).read_text() for one in names}

    def put(content):
        for one, text in content.items():
            (base / "config" / one).write_text(text)

    ticket = login()  # The browser part before has ended the older session.

    def call(action, revision=bytes(8), on=1, name=b"", key=b"", ticket=ticket):
        r = ask(b"\x01\x42" + ticket + bytes([action]) + revision + bytes([on, len(name)]) + name.ljust(32, b"\0") +
                bytes([len(key)]) + key.ljust(63, b"\0"))
        assert len(r) in (1, 50), r
        return r

    def settled(content):
        end = time.monotonic() + 15
        # The rename settles a change. The copies are removed just after it.
        while files() != content or keep.exists() or (build / "keep.done").exists():
            assert time.monotonic() < end, (files(), keep.exists())
            time.sleep(.05)
    put(before)
    key = b"visitor $(id) key"
    first = call(26)
    rev = first[3:11]
    # No guest network yet. The radio for 5 GHz is switched off.
    assert first == b"\0\0\0" + rev + b"\0" + bytes([1 | 2 << 2]) + bytes(4) + b"\0" + bytes(32), first
    assert call(27, rev, ticket=bytes(64)) == b"\2" and call(25) == call(30) == b"\4"
    for bad in ({"name": b""}, {"name": b"it's", "key": key}, {"name": b"a\nset", "key": key}, {"name": b"x", "key": b"short"},
                {"name": b"x", "key": b"quote ' quote"}, {"name": b"x", "key": key, "on": 2}):
        assert call(27, rev, **bad)[1] == 1, bad
    assert call(27, rev, name=b"Guest")[1] == 4  # Never an open network.
    assert call(27, name=b"Guest", key=key)[1] == 2 and call(28)[1] == call(29)[1] == 7
    for one in names:
        (base / "staged" / one).write_text('[["x", null, "zone"]]')
        assert call(27, rev, name=b"Guest", key=key)[1] == 3, one
        (base / "staged" / one).unlink()
    (base / "config/firewall").write_text(FIREWALL.replace("name 'wan'", "name 'outside'"))
    r = call(26)
    assert r[11] == 8 and call(27, r[3:11], name=b"Guest", key=key)[1] == 1
    put(before)
    # Any step that fails brings all four back.
    for tool in ("network", "firewall", "dnsmasq"):
        (build / "init" / tool).rename(build / "init/away")
        assert call(27, rev, name=b"Guest", key=key)[1] == 5, tool
        (build / "init/away").rename(build / "init" / tool)
        settled(before)
    (build / "no-radio").touch()
    assert call(27, rev, name=b"Guest", key=key)[1] == 5
    (build / "no-radio").unlink()
    settled(before)

    log.unlink()
    r = call(27, rev, name="অতিথি".encode(), key=key)
    assert r[1] == 0 and 0 < r[2] <= 6 and r[11:18] == bytes([3, 9, 10, 77, 4, 1, 15]) and key not in r, r
    assert r[18:33].decode() == "অতিথি" and key.decode() not in log.read_text()
    order = [log.read_text().index(one) for one in ("firewall reload", "network reload", "dnsmasq reload", "wifi reload")]
    assert order == sorted(order)  # The rules are there before the network.
    # Until the answer, no other part changes, shows or answers it.
    assert sorted(p.name for p in keep.iterdir()) == sorted([*names, "after"])
    blank = bytes(107)
    for action, result in ((3, 0), (5, 7), (6, 7)):
        w = ask(b"\x01\x36" + ticket + bytes([action, 0]) + blank)
        assert w[1] == result and w[4] == 0 and w[2] == 2  # Not a customer network.
    assert call(28)[1] == 0 and not keep.exists() and not (build / "keep.done").exists()
    kept = files()
    for one in names:
        assert kept[one].startswith(before[one]), one
    added = {one: kept[one][len(before[one]):] for one in names}
    assert added["network"] == """config device 'kahaf_guest_dev'
\toption name 'br-kguest'
\toption type 'bridge'

config interface 'kahaf_guest'
\toption device 'br-kguest'
\toption proto 'static'
\toption netmask '255.255.255.0'
\toption ipaddr '10.77.4.1'

""", added["network"]
    assert added["firewall"].count("config ") == 4 and "option input 'REJECT'" in added["firewall"]
    assert "option forward 'REJECT'" in added["firewall"] and added["firewall"].count("ACCEPT") == 3
    assert added["wireless"].count("isolate '1'") == added["wireless"].count("encryption 'sae-mixed'") == 2
    assert added["wireless"].count(f"key '{key.decode()}'") == 2 and added["wireless"].count("disabled '0'") == 2

    # Off keeps the password and the network. Late, stopped and crashed changes return as one.
    def unanswered():
        r = call(27, call(26)[3:11], on=0, name=b"Lost")
        assert r[1] == 0 and r[11] == 2 and r[13:17] == bytes([10, 77, 4, 1]) and files() != kept, r
    unanswered()
    settled(kept)
    unanswered()
    log.unlink()
    assert call(29)[1] == 0 and files() == kept
    order = [log.read_text().index(one) for one in ("wifi reload", "dnsmasq reload", "network reload", "firewall reload")]
    assert order == sorted(order)
    unanswered()
    stop(helper, 0)
    settled(kept)
    helper = again(lambda: call(26)[1] == 0)
    unanswered()
    helper.kill()
    helper.wait()
    # A power cut after the first file came back must not leave a mix.
    (keep / "after").unlink()
    (base / "config/network").write_text((keep / "network").read_text())
    helper = again(lambda: call(26)[1] == 0)
    settled(kept)
    # Settled just before a power cut: the copies are leftovers, not a way back.
    unanswered()
    helper.kill()
    helper.wait()
    newer = files()
    keep.rename(build / "keep.done")
    helper = again(lambda: call(26)[1] == 0)
    settled(newer)
    put(kept)
    # Another change to one of the files leaves all of them alone.
    unanswered()
    other = {**files(), "dhcp": files()["dhcp"].replace("'240'", "'100'")}
    put(other)
    settled(other)
    # Settings of somebody else under these names are not touched.
    for one, old, new in (("network", "br-kguest'\n\toption proto", "br-lan'\n\toption proto"),
                          ("wireless", "network 'kahaf_guest'", "network 'personal'")):
        put({**kept, one: kept[one].replace(old, new)})
        r = call(26)
        assert r[11] & 4 and call(27, r[3:11], name=b"x", key=key)[1] == 1, one
    # A weakened firewall is put right by the next change.
    put({**kept, "firewall": kept["firewall"].replace("REJECT'\n\toption output", "ACCEPT'\n\toption output")})
    assert call(27, call(26)[3:11], name=b"Visitors")[1] == 0 and call(28)[1] == 0
    assert files()["firewall"] == kept["firewall"] and files()["wireless"].count(key.decode()) == 2
    routes.write_text(head + "tun0\t00004D0A\t00000000\t0001\t0\t0\t0\t0000FFFF\t0\t0\t0\n")
    put(before)
    assert call(27, rev, name=b"Guest", key=key)[1] == 5  # No free subnet.
    settled(before)
    routes.write_text(head)
    print("PASS guest Wi-Fi: own subnet and zone, confirmed, late, stopped, crashed, foreign and failed changes")
    (build / "patient").touch()
    browse("visitors")
    (build / "patient").unlink()
    assert "br-kguest" in files()["network"] and "'Visitors 2'" in files()["wireless"] and not keep.exists()
    put(before)
    (base / "config/network").write_text(NETWORK)
    reaches(base, keep, log, option)
    return helper


REMOTE = """config zone 'kahaf_remote'
\toption name 'kremote'
\tlist device 'ztkahaf'
\toption input 'REJECT'
\toption output 'ACCEPT'
\toption forward 'REJECT'

"""
CLIENTS = """config zone 'kahaf_customer'
\toption name 'kcustomer'
\tlist network 'clients'
\toption input 'REJECT'

"""


def reaches(base, keep, log, option):
    """Customer routers through ZeroTier: one rule, off by default, only in the right zones."""
    live, ticket = base / "config/firewall", login()

    def call(action, new=0, seen=0, ticket=ticket):
        r = ask(b"\x01\x47" + ticket + bytes([action, new, seen]))
        assert len(r) in (1, 13), r
        return r
    ready = FIREWALL + REMOTE + CLIENTS
    live.write_text(ready)
    assert call(33) == b"\0\0\0\1" + bytes(9)  # ZeroTier is not set up.
    assert call(33, ticket=bytes(64)) == b"\2" and call(32) == call(35) == b"\4"
    option("remote", "1")
    for address in ("", "10.99.0", "::1"):
        option("remote_address", address)
        assert call(33)[3] == 1 and call(34, 1)[1] == 1, address
    option("remote_address", "10.99.0.1")
    # Zones that somebody changed, shares with another network, or has twice.
    for text, missing in ((ready.replace("REJECT'\n\toption output", "ACCEPT'\n\toption output"), 1), (ready.replace("forward 'REJECT'", "forward 'ACCEPT'"), 1),
                          (FIREWALL + CLIENTS, 1), (FIREWALL + REMOTE, 2), (ready.replace("network 'clients'", "network 'clients'\n\tlist network 'personal'"), 2),
                          (ready + CLIENTS.replace("kahaf_customer", "other"), 2), (ready.replace("'kcustomer'", "'wan'"), 2), (ready.replace("'kcustomer'", "'k;x'"), 2)):
        live.write_text(text)
        assert call(33) == b"\0\0\0" + bytes([missing]) + bytes(9) and call(34, 1)[1] == 1 and live.read_text() == text, text
    live.write_text(ready)
    # The customer network is 10.66.4.0/23, the route one bit larger.
    off, on = (b"\0\0" + bytes([one, 0, 10, 66, 4, 0, 22, 10, 99, 0, 1]) for one in (0, 1))
    assert call(33) == off and call(34, 1, 1)[1] == 2 and call(34, 2)[1] == call(34, 0, 2)[1] == 1 and call(34)[1] == 0
    (base / "staged/firewall").write_text('[["x", null, "zone"]]')
    assert call(34, 1)[1] == 3
    (base / "staged/firewall").unlink()
    (build / "init/firewall").rename(build / "init/away")
    assert call(34, 1)[1] == 5
    (build / "init/away").rename(build / "init/firewall")
    assert live.read_text() == ready and not keep.exists()
    log.unlink()
    assert call(34, 1) == on and call(33) == on and not keep.exists() and log.read_text().count("firewall reload") == 1
    rule = """config rule 'kahaf_remote_customers'
\toption name 'Kahaf-Customers-ZeroTier'
\toption src 'kremote'
\toption dest 'kcustomer'
\toption proto 'tcp'
\toption family 'ipv4'
\toption dest_port '80 443 8080 8443'
\toption target 'ACCEPT'

"""
    opened = FIREWALL + REMOTE + CLIENTS[:-1] + "\toption masq '1'\n\n"
    assert live.read_text() == opened + rule, live.read_text()
    # ZeroTier went away meanwhile. Turning it off always works.
    option("remote", "0")
    assert call(33) == b"\0\0\1\1" + bytes(9) and call(34, 0, 1)[1:4] == b"\0\0\1" and live.read_text() == opened
    option("remote", "1")
    # A rest that somebody else changed is replaced as a whole.
    live.write_text(opened + rule.replace("ACCEPT", "DROP").replace("\toption proto", "\toption src_ip '10.99.0.7'\n\toption proto"))
    assert call(33) == off and call(34, 1) == on and live.read_text() == opened + rule
    assert call(34, 0, 1) == off and live.read_text() == opened
    browse("reach")
    assert live.read_text() == opened
    option("remote", "0")
    live.write_text(FIREWALL)
    print("PASS customer routers from outside: one rule for web ports, only between the right zones, off again without a trace")


def wireless(option, log, helper):
    """Customer Wi-Fi: only our networks, and always a way back."""
    base, keep = build / "uci-root", build / "keep"
    (base / "config").mkdir(parents=True)
    (base / "staged").mkdir()
    live = base / "config/wireless"
    live.write_text(WIRELESS)
    live.chmod(0o600)
    (base / "config/network").write_text(NETWORK)
    (build / "wifi").write_text(f"#!/bin/sh\n[ ! -e {build}/no-radio ] || exit 1\necho wifi $* >>{log}\n")
    (build / "wifi").chmod(0o755)
    ticket = login()

    def call(action, index=0, revision=bytes(8), on=1, security=1, name=b"", key=b"", ticket=ticket):
        return ask(b"\x01\x36" + ticket + bytes([action, index]) + revision + bytes([on, security, len(name)]) +
                   name.ljust(32, b"\0") + bytes([len(key)]) + key.ljust(63, b"\0"))

    def seen(index=0):
        r = call(3, index)
        assert len(r) == 50 and r[1] == 0 and not r[18 + r[17]:].strip(b"\0"), r
        return {"count": r[2], "left": r[4], "rev": r[5:13], "on": r[13], "security": r[14], "flags": r[15],
                "band": r[16], "name": r[18:18 + r[17]]}
    assert call(3)[1] == 6  # The gate is closed.
    option("network", "1")
    one, two = seen(), seen(1)
    assert one == {"count": 2, "left": 0, "rev": one["rev"], "on": 1, "security": 255, "flags": 1, "band": 2,
                   "name": b"Rahim's shop"}
    assert two == {**one, "on": 0, "security": 0, "flags": 2, "band": 5, "name": b"Open 5"}
    option("customer", "management")
    assert call(3)[1:3] == b"\0\0"  # Never a network of the management interface.
    option("customer", "customer")

    rev, key = one["rev"], b'new "$(id)" key;'
    assert call(4, 0, rev, ticket=bytes(64)) == b"\2" and call(2) == b"\4" and call(7) == b"\4"
    for bad in ({"name": b""}, {"name": b"it's"}, {"name": b"a\nset"}, {"name": b"x", "key": b"short"},
                {"name": b"x", "key": b"quote ' quote"}, {"name": b"x", "key": "কাহাফ ওএস".encode()},
                {"name": b"x", "on": 4}, {"name": b"x", "security": 3}, {"name": b"x", "security": 0, "key": key}):
        assert call(4, 0, rev, **bad)[1] == 1, bad
    assert call(4, 1, rev, name=b"x", security=1)[1] == 4  # An open network gets a password first.
    assert call(4, 2, rev, name=b"x")[1] == 2 and call(4, 0, bytes(8), name=b"x")[1] == 2
    (base / "staged/wireless").write_text('[["home", "ssid", "Draft"]]')
    assert call(4, 0, rev, name=b"x")[1] == 3
    (base / "staged/wireless").unlink()
    edits = build / "luci/uci-a1b2"
    edits.mkdir(parents=True)
    (edits / "wireless").write_text("wireless.home.ssid='Draft'\n")
    assert call(4, 0, rev, name=b"x")[1] == 3 and live.read_text() == WIRELESS
    shutil.rmtree(build / "luci")
    for obstacle in (base / "broken", build / "no-radio"):
        obstacle.touch()
        assert call(4, 0, rev, name=b"x")[1] == 5
        obstacle.unlink()
        assert live.read_text() == WIRELESS and not keep.exists() and not (base / "staged/wireless").exists()
    assert call(5)[1] == call(6)[1] == 7 and live.read_text() == WIRELESS

    # Kept: only the named options of the one network differ.
    log.unlink()
    name = "দোকান ১".encode()
    r = call(4, 0, rev, name=name, key=key)
    assert r[1] == 0 and 0 < r[4] <= 6 and r[14] == 1 and key not in r
    assert keep.stat().st_mode & 0o777 == 0o700 and (keep / "wireless").stat().st_mode & 0o777 == 0o600
    assert (keep / "wireless").read_text() == WIRELESS
    assert key.decode() not in log.read_text() and "wifi reload" in log.read_text()
    assert call(4, 0, r[5:13], name=b"x")[1] == 3  # One change at a time.
    assert call(5)[1] == 0 and not keep.exists()
    changed = WIRELESS.replace("Rahim'\\''s shop", name.decode()).replace("psk2+ccmp", "sae-mixed").replace(
        "old customer key'", key.decode() + "'").replace(
        key.decode() + "'\n", key.decode() + "'\n\toption disabled '0'\n")
    assert live.read_text() == changed, live.read_text()

    # Not confirmed: back in time, and at once on request.
    def unanswered(**how):
        r = call(4, 0, seen()["rev"], name=b"Lost", on=0, **how)
        assert r[1] == 0 and "'Lost'" in live.read_text()
    def back(seconds):
        end = time.monotonic() + seconds
        while live.read_text() != changed or keep.exists():
            assert time.monotonic() < end, live.read_text()
            time.sleep(.05)
    begin = time.monotonic()
    unanswered()
    back(9)
    assert time.monotonic() - begin > 4 and seen()["left"] == 0
    assert live.stat().st_mode & 0o777 == 0o600 and live.stat().st_uid == 0
    unanswered(security=0)
    assert call(6)[1] == 0 and live.read_text() == changed
    # A stop, a crash and a closed gate end the same way.
    unanswered()
    stop(helper, 0)
    assert live.read_text() == changed and not keep.exists()

    def again(ready=lambda: call(3)[1] == 0):
        one = subprocess.Popen([build / "control-helper", state], env=env)
        processes.append(one)
        end = time.monotonic() + 10
        while not ready():
            assert one.poll() is None and time.monotonic() < end
            time.sleep(.05)
        return one
    helper = again()
    unanswered()
    helper.kill()
    helper.wait()
    helper = again()
    back(2)
    unanswered()
    helper.kill()
    helper.wait()
    subprocess.run([build / "control-helper", "recover"], check=True, timeout=40)
    assert live.read_text() == changed and not keep.exists()
    # Somebody else's newer settings are never overwritten.
    helper = again()
    unanswered()
    other = live.read_text().replace("Owner", "Owner 2")
    live.write_text(other)
    end = time.monotonic() + 9
    while keep.exists():
        assert time.monotonic() < end
        time.sleep(.05)
    assert live.read_text() == other
    print("PASS customer Wi-Fi: own networks only, no key shown, confirmed, late, stopped, crashed and foreign changes")
    live.write_text(WIRELESS)
    r = call(4, 0, seen()["rev"], on=3, security=255, name=b"Rahim s shop")
    assert r[1] == 0 and r[13] == 1 and r[15] == 5 and live.read_text().count("isolate '1'") == 1
    assert call(6)[1] == 0 and live.read_text() == WIRELESS and seen()["flags"] == 1
    radios(live, keep, call, ticket, option)
    personal(live, keep, call, option)
    addresses(base, keep, log, ticket, option)
    helper = guests(base, keep, log, helper, again, option)
    live.write_text(WIRELESS)
    # The page shows the new name before it goes back by itself. That takes a slow machine more than 6 seconds.
    (build / "browsed").touch()
    browse("wifi")
    (build / "browsed").unlink()
    live.write_text(WIRELESS)
    # No timeout is under test here, and a slow machine needs more than 6 seconds.
    (build / "patient").touch()
    browse("radio")
    live.write_text(WIRELESS.replace("\toption country 'BD'\n", "").replace("channel '100'", "channel '36'"))
    browse("radio_local")
    assert "channel '149'" in live.read_text() and live.read_text().count("country 'BD'") == 2 and "'HE80'" in live.read_text()
    live.write_text(WIRELESS)
    browse("own_wifi")
    assert live.read_text().count("option network 'personal'") == 2 and "'kahaf_home5'" in live.read_text() and not keep.exists()
    live.write_text(WIRELESS)
    browse("wifi_apart")
    (build / "patient").unlink()
    browse("dhcp")
    assert live.read_text() == WIRELESS.replace("option encryption 'psk2+ccmp'\n\toption key 'old customer key'\n",
        "option encryption 'psk2+ccmp'\n\toption key 'old customer key'\n\toption disabled '0'\n\toption isolate '1'\n").replace(
        "Rahim'\\''s shop", "Shop Wi-Fi") and not keep.exists(), live.read_text()


def radios(live, keep, wifi, ticket, option):
    """Channel, mode and power of the radios with a customer Wi-Fi."""
    def call(action, index=0, revision=bytes(8), values=(255, 255, 255, 255), country=bytes(2), ticket=ticket):
        r = ask(b"\x01\x40" + ticket + bytes([action, index]) + revision + bytes(values) + country)
        assert len(r) in (1, 21), r
        return r
    one, two = call(22), call(22, 1)
    assert one[1:5] == b"\0\2\0\0" and one[13:] == bytes([2, 0, 255, 255, 0, 2, 0, 0]), one
    # What the page does not offer is still shown, and the owner's own networks count as such.
    assert two[1:5] == b"\0\2\1\0" and two[13:] == bytes([5, 100, 6, 160, 23, 3]) + b"BD", two
    rev = one[5:13]
    assert call(23, 0, rev, ticket=bytes(64)) == b"\2" and call(21) == b"\4" and call(24) == b"\4"
    for index, bad in ((0, (12, 6, 20, 0)), (0, (36, 6, 20, 0)), (0, (6, 6, 80, 0)), (0, (6, 5, 20, 0)), (0, (6, 7, 20, 0)),
                       (0, (6, 6, 30, 0)), (0, (6, 255, 20, 0)), (0, (6, 6, 255, 0)), (0, (6, 6, 20, 31)),
                       (1, (6, 6, 20, 0)), (1, (52, 6, 80, 0)), (1, (38, 6, 20, 0)), (1, (165, 6, 20, 0)), (1, (36, 4, 20, 0)),
                       (1, (36, 6, 160, 0)), (1, (36, 6, 80, 0)), (1, (48, 255, 255, 255))):
        assert call(23, index, rev, bad)[1] == 1, bad
    # Bangladesh allows the upper channels only, up to 80 MHz. The page sets no other country.
    for index, bad, country in ((0, (6, 6, 20, 0), b"BD"), (1, (149, 6, 80, 0), b"IN"), (1, (149, 6, 80, 0), b"B\0"),
                                (1, (149, 6, 80, 0), b"\0D"), (1, (255, 6, 80, 0), b"BD"), (1, (149, 255, 255, 0), b"BD")):
        assert call(23, index, rev, bad, country)[1] == 1, (bad, country)
    assert call(23, 2, rev)[1] == 2 and call(23, 0, bytes(8), (6, 6, 20, 0))[1] == 2
    option("customer", "management")
    assert call(22)[1:3] == b"\0\0"
    option("customer", "customer")
    option("network", "0")
    assert call(22)[1] == 6
    option("network", "1")
    assert live.read_text() == WIRELESS and not keep.exists()

    r = call(23, 0, rev, (6, 6, 40, 10))
    assert r[1] == 0 and 0 < r[4] <= 6 and r[13:18] == bytes([2, 6, 6, 40, 10])
    assert call(23, 1, r[5:13], (149, 6, 80, 0))[1] == 3 and wifi(4, 0, r[5:13], name=b"x")[1] == 3
    assert wifi(5)[1] == 0 and not keep.exists()  # The Wi-Fi part keeps it.
    kept = WIRELESS.replace("band '2g'\n", "band '2g'\n\toption channel '6'\n\toption htmode 'HE40'\n\toption txpower '10'\n")
    assert live.read_text() == kept, live.read_text()
    # Only the channel moves. Then the maximum power removes the limit.
    r = call(23, 1, call(22, 1)[5:13], (149, 255, 255, 255))
    assert r[1] == 0 and r[14:18] == bytes([149, 6, 160, 23]) and wifi(6)[1] == 0 and live.read_text() == kept
    r = call(23, 1, call(22, 1)[5:13], (0, 5, 80, 0))
    assert r[1] == 0 and r[14:18] == bytes([0, 5, 80, 0]) and "txpower '23'" not in live.read_text()
    assert "channel 'auto'" in live.read_text() and "htmode 'VHT80'" in live.read_text()
    end = time.monotonic() + 9
    while live.read_text() != kept or keep.exists():
        assert time.monotonic() < end, live.read_text()
        time.sleep(.05)
    # A new router has no country. Then only the lower channels start, unless the country comes with the channel.
    fresh = WIRELESS.replace("\toption country 'BD'\n", "").replace("channel '100'", "channel '36'").replace("HE160", "HE80")
    live.write_text(fresh)
    r = call(22, 1)
    assert r[13:] == bytes([5, 36, 6, 80, 23, 3, 0, 0])
    for values, country in (((149, 6, 80, 0), bytes(2)), ((255, 255, 255, 255), b"BD"), ((44, 6, 80, 0), b"BD")):
        assert call(23, 1, r[5:13], values, country)[1] == 1, (values, country)
    assert call(23, 1, r[5:13], (44, 255, 255, 255))[1] == 0 and wifi(6)[1] == 0 and live.read_text() == fresh
    r = call(23, 1, r[5:13], (149, 255, 255, 255), b"BD")
    assert r[1] == 0 and r[13:] == bytes([5, 149, 6, 80, 23, 3]) + b"BD" and wifi(5)[1] == 0
    assert live.read_text() == fresh.replace("channel '36'", "channel '149'").replace("band '2g'\n", "band '2g'\n\toption country 'BD'\n").replace(
        "disabled '1'\n\nconfig wifi-iface 'home'", "disabled '1'\n\toption country 'BD'\n\nconfig wifi-iface 'home'"), live.read_text()
    live.write_text(WIRELESS)
    print("PASS radio channel, mode, power and country: valid values only, confirmed, undone and late")


def personal(live, keep, wifi, option):
    """The owner's own Wi-Fi: on the management network only, never open."""
    r = wifi(30)
    rev = r[5:13]
    assert r[1:5] == b"\0\1\0\0" and r[13:17] == bytes([1, 2, 1 | 8 | 16, 2]) and r[18:23] == b"Owner", r
    assert b"private" not in r and wifi(3)[18:30] == b"Rahim's shop"
    key = b'own "$(id)" key'
    for bad in ({"security": 0}, {"name": b""}, {"name": b"it's"}, {"security": 3}, {"key": b"short"}):
        assert wifi(31, 0, rev, **{"name": b"x", "key": b"", **bad})[1] == 1, bad
        assert wifi(32, 5, rev, **{"name": b"x", "key": key, **bad})[1] == 1, bad
    assert wifi(31, 1, rev, name=b"x")[1] == wifi(31, 0, bytes(8), name=b"x")[1] == wifi(32, 5, bytes(8), name=b"x", key=key)[1] == 2
    assert wifi(32, 5, rev, name=b"x")[1] == 4 and wifi(32, 5, rev, name=b"x", security=255, key=key)[1] == 1
    for band in (0, 1, 3, 6, 255):
        assert wifi(32, band, rev, name=b"x", key=key)[1] == 1, band
    option("customer", "management")
    assert wifi(30)[1:3] == b"\0\0" and wifi(32, 5, rev, name=b"x", key=key)[1] == 1
    option("customer", "customer")
    assert live.read_text() == WIRELESS and not keep.exists()
    # A name change keeps the password and the security.
    r = wifi(31, 0, rev, name="বাসা".encode(), security=255)
    assert r[1] == 0 and r[4] and r[14] == 2 and wifi(3)[4] and wifi(32, 5, r[5:13], name=b"x", key=key)[1] == 3
    assert live.read_text() == WIRELESS.replace("'Owner'", "'বাসা'").replace(
        "private owner key'\n", "private owner key'\n\toption disabled '0'\n") and wifi(6)[1] == 0 and live.read_text() == WIRELESS
    # An open one gets a password with the first change.
    live.write_text(WIRELESS.replace("encryption 'sae'\n\toption key 'private owner key'", "encryption 'none'"))
    rev = wifi(30)[5:13]
    assert wifi(31, 0, rev, name=b"x", security=255)[1] == wifi(31, 0, rev, name=b"x", security=1)[1] == 4
    live.write_text(WIRELESS)
    r = wifi(32, 5, wifi(30)[5:13], name=b"Owner 5G", key=key)
    assert r[1] == 0 and r[2] == 2 and key not in r and wifi(5)[1] == 0 and not keep.exists()
    added = """config wifi-iface 'kahaf_home5'
\toption device 'radio1'
\toption mode 'ap'
\toption network 'personal'
\toption ssid 'Owner 5G'
\toption encryption 'sae-mixed'
\toption key 'own "$(id)" key'
\toption isolate '0'
\toption disabled '0'

"""
    assert live.read_text() == WIRELESS + added, live.read_text()
    r = wifi(30, 1)
    assert r[2] == 2 and r[13:17] == bytes([1, 1, 1 | 2 | 8, 5]) and r[18:26] == b"Owner 5G", r  # That radio is off.
    assert wifi(32, 5, r[5:13], name=b"x", key=key)[1] == 1 and wifi(3)[2] == 2
    # Nobody confirms.
    assert wifi(32, 2, r[5:13], name=b"Lost", key=key, on=0)[1] == 0 and "kahaf_home2" in live.read_text()
    end = time.monotonic() + 9
    while live.read_text() != WIRELESS + added or keep.exists():
        assert time.monotonic() < end, live.read_text()
        time.sleep(.05)
    live.write_text(WIRELESS)
    print("PASS personal Wi-Fi: listed apart, never open, one new network per band, confirmed, undone and late")


def uplinks(base, keep, log, ticket, option):
    """Internet connection: one named interface, valid values and the same way back."""
    live, state = base / "config/network", build / "ubus.json"
    live.write_text(NETWORK + WAN)
    live.chmod(0o600)
    (build / "ubus").write_text(f"#!/bin/sh\n[ \"$1 $2 $3 $4\" = '-S call network.interface.wan status' ] && cat {state}\n")
    (build / "ubus").chmod(0o755)

    def ip4(text):
        return bytes(map(int, text.split("."))) if text else bytes(4)

    def call(action, revision=bytes(8), kind=1, address="", prefix=0, gateway="", dns=("", ""), user=b"", secret=b"", mac=bytes(6), vlan=0, ticket=ticket):
        r = ask(b"\x01\x3b" + ticket + bytes([action]) + revision + bytes([kind]) + ip4(address) + bytes([prefix]) +
                ip4(gateway) + ip4(dns[0]) + ip4(dns[1]) + bytes([len(user)]) + user.ljust(48, b"\0") +
                bytes([len(secret)]) + secret.ljust(48, b"\0") + mac + vlan.to_bytes(2, "big"))
        assert len(r) in (1, 97), r
        return r

    def rev():
        return call(16)[4:12]
    assert call(16) == b"\0\6" + bytes(95)  # Not named, so it is off.
    for name in ("clients", "personal", "missing", "wan;x"):
        option("uplink", name)
        assert call(16)[1] == 6 and call(17)[1] == 2, name
    option("uplink", "wan")
    first = call(16)
    assert first == b"\0\0\1\0" + first[4:12] + bytes(9) + ip4("9.9.9.9") + bytes(4 + 1 + 4 + 1 + 48 + 14), first
    state.write_text('{"up":true,"pending":false,"ipv4-address":[{"address":"100.64.7.9","mask":24}]}')
    assert call(16)[29:34] == b"\x18" + ip4("100.64.7.9")
    state.write_text('{"up":false,"pending":true,"ipv4-address":[]}')
    assert call(16)[29:34] == b"\x08" + bytes(4)
    assert call(16, ticket=bytes(64)) == b"\2" and call(15) == b"\4" and call(20) == b"\4"
    assert call(18)[1] == call(19)[1] == 7

    fixed = {"kind": 3, "address": "203.0.113.10", "prefix": 24, "gateway": "203.0.113.1", "dns": ("1.1.1.1", "8.8.8.8")}
    before = live.read_text()
    for bad in ({"kind": 0}, {"kind": 4}, {"address": "10.0.0.2"}, {"user": b"x"}, {"dns": ("", "1.1.1.1")}, {"dns": ("127.0.0.1", "")},
                {"dns": ("224.0.0.1", "")}, {"mac": b"\1" + bytes(5)}, {"mac": b"\xff" * 6}, {"vlan": 4095}, {"kind": 2}, {"kind": 2, "user": b"it's"}, {"kind": 2, "user": b"a\nset"},
                {"kind": 2, "user": b"x", "secret": b"'"}, {**fixed, "dns": ("", "")}, {**fixed, "prefix": 31}, {**fixed, "prefix": 7},
                {**fixed, "gateway": "203.0.112.1"}, {**fixed, "gateway": "203.0.113.10"}, {**fixed, "gateway": "203.0.113.255"},
                {**fixed, "address": "203.0.113.0"}, {**fixed, "address": "127.0.0.2", "gateway": "127.0.0.1"},
                # Inside, around and equal to the customer network.
                {**fixed, "address": "10.66.5.9", "gateway": "10.66.5.1", "prefix": 28},
                {**fixed, "address": "10.1.1.1", "gateway": "10.1.1.2", "prefix": 8},
                {**fixed, "address": "10.66.4.9", "gateway": "10.66.4.1", "prefix": 23}):
        assert call(17, rev(), **bad)[1] == 1, bad
    assert call(17, rev(), kind=2, user=b"home@isp")[1] == 4 and call(17)[1] == 2 and live.read_text() == before
    # The service fails, so the old file is back at once.
    network = build / "init/network"
    assert call(17, rev(), **fixed)[1] == 5 and live.read_text() == before and not keep.exists()
    network.write_text(f"#!/bin/sh\necho network $* >>{log}\n")
    network.chmod(0o755)
    log.unlink()
    r = call(17, rev(), **fixed)
    assert r[1:3] == b"\0\3" and 0 < r[3] <= 6 and r[12:29] == ip4("203.0.113.10") + b"\x18" + ip4("203.0.113.1") + \
        ip4("1.1.1.1") + ip4("8.8.8.8"), r
    assert log.read_text().count("network reload") == 1, log.read_text()
    assert call(17, r[4:12])[1] == 3 and call(18)[1] == 0 and not keep.exists()
    text = live.read_text()
    assert text.startswith(NETWORK) and "macaddr '02:00:00:00:00:01'" in text and "peerdns" not in text and \
        text.count("netmask '255.255.255.0'") == 1 and "'9.9.9.9'" not in text and "option proto 'dhcpv6'" in text, text
    # PPPoE keeps its saved password, and never sends it back.
    word = b'a "$(id)" b; #%'
    r = call(17, rev(), kind=2, user=b"home@isp", secret=word)
    assert r[1:3] == b"\0\2" and r[29] & 1 and r[34:43] == b"\x08home@isp" and word not in r and call(18)[1] == 0
    text = live.read_text()
    assert f"password '{word.decode()}'" in text and "gateway" not in text and "203.0.113" not in text and "dns" not in text
    assert word.decode() not in log.read_text()
    r = call(17, rev(), kind=2, user=b"other", dns=("1.1.1.1", ""))
    assert r[1] == 0 and "peerdns '0'" in live.read_text() and word.decode() in live.read_text()
    end = time.monotonic() + 9
    while keep.exists():
        assert time.monotonic() < end
        time.sleep(.05)
    assert live.read_text() == text
    # Another hardware address: a device section of our own, or the one that
    # exists, whose earlier address returns.
    (build / "net/wan0").mkdir(parents=True, exist_ok=True)
    (build / "net/wan0/address").write_text("02:00:00:00:00:aa\n")
    mine, second = bytes.fromhex("0211223344ff"), bytes.fromhex("021122334400")
    assert call(16)[83:95] == bytes(6) + bytes.fromhex("0200000000aa")
    r = call(17, rev(), mac=mine)
    assert r[1] == 0 and r[83:89] == mine and call(18)[1] == 0, r
    made = live.read_text()
    assert "config device 'kahaf_uplink'" in made and "option name 'wan0'" in made and "macaddr '02:11:22:33:44:ff'" in made and \
        "kahaf_mac 'none'" in made and "macaddr '02:00:00:00:00:01'" in made, made
    r = call(17, rev(), mac=second)
    assert r[83:89] == second and call(18)[1] == 0 and "kahaf_mac 'none'" in live.read_text()
    assert call(17, rev())[83:89] == bytes(6) and call(18)[1] == 0 and "kahaf_uplink" not in live.read_text()
    for old in ("\toption macaddr '02:00:00:00:00:77'\n", ""):
        live.write_text(NETWORK + WAN + f"config device 'port'\n\toption name 'wan0'\n{old}\toption mtu '1492'\n\n")
        assert call(16)[83:89] == bytes(6) and call(17, rev(), mac=mine)[83:89] == mine and call(18)[1] == 0
        made = live.read_text()
        assert "02:00:00:00:00:77" in made or not old
        assert "macaddr '02:11:22:33:44:ff'" in made and "mtu '1492'" in made and "kahaf_uplink" not in made, made
        assert call(17, rev())[83:89] == bytes(6) and call(18)[1] == 0
        made = live.read_text()
        assert old in made and "02:11:22" not in made and "kahaf_mac" not in made and "mtu '1492'" in made, made
    # A VLAN of the provider. IPv6 moves along, the hardware address stays on the port.
    live.write_text(NETWORK + WAN)
    r = call(17, rev(), vlan=35, mac=mine)
    assert r[1] == 0 and r[95:] == b"\0\x23" and r[83:89] == mine and call(18)[1] == 0, r
    made = live.read_text()
    assert made.count("option device 'wan0.35'") == 2 and "option name 'wan0'" in made and "option device 'customer'" in made, made
    r = call(17, rev(), vlan=4094)
    assert r[95:] == b"\x0f\xfe" and call(19)[1] == 0 and live.read_text() == made
    option("management", "wan0")
    assert call(17, rev())[1] == 1 and live.read_text() == made
    option("management", "management")
    assert call(17, rev())[95:] == bytes(2) and call(18)[1] == 0 and live.read_text().count("option device 'wan0'") == 2
    live.write_text((NETWORK + WAN).replace("wan0", "a-long-uplink"))
    assert call(17, rev(), vlan=100)[1] == 1 and call(17, rev(), vlan=9)[1] == 0 and call(19)[1] == 0
    # Forms that this page does not write.
    live.write_text(text.replace("home@isp", "x" * 49).replace("proto 'pppoe'", "proto 'pppoe'\n\toption dns '1.1.1.1 2001:db8::1'"))
    r = call(16)
    assert r[29] & 7 == 7 and r[34] == 0 and r[21:29] == ip4("1.1.1.1") + bytes(4)
    live.write_text(text.replace("proto 'pppoe'", "proto 'qmi'"))
    assert call(16)[2] == 0 and call(17, rev())[1] == 1
    live.write_text(NETWORK + WAN)
    state.write_text('{"up":true,"ipv4-address":[{"address":"100.64.7.9","mask":24}]}')
    browse("uplink")
    assert live.read_text() == NETWORK + WAN and not keep.exists()
    option("uplink", "")
    live.write_text(NETWORK)
    print("PASS internet connection: named interface only, valid addresses, kept password, confirmed, late and failed")


def addresses(base, keep, log, ticket, option):
    """Customer DHCP: the same guard, and only values that fit the subnet."""
    live = base / "config/dhcp"
    live.write_text(DHCP)
    live.chmod(0o600)

    def call(action, revision=bytes(8), start=20, limit=300, minutes=120, on=1, index=0):
        r = ask(b"\x01\x37" + ticket + bytes([action, index]) + revision + bytes([on]) +
                b"".join(n.to_bytes(2, "big") for n in (start, limit, minutes)))
        assert len(r) == 25 or len(r) == 1, r
        return r
    router = bytes([10, 66, 4, 1, 23])
    first = call(7)
    rev = first[5:13]
    assert first == b"\0\0\1\0\0" + rev + b"\1\0\x14\x01\x2c\0\x78" + router
    assert call(6) == b"\4" and call(11) == b"\4" and call(9)[1] == call(10)[1] == 7
    for bad in ({"start": 0}, {"limit": 0}, {"start": 211}, {"start": 65535, "limit": 65535}, {"minutes": 4},
                {"minutes": 10081}, {"minutes": 0}, {"on": 2}):
        assert call(8, rev, **bad)[1] == 1, bad
    assert call(8, rev, index=1)[1] == 2 and call(8)[1] == 2 and live.read_text() == DHCP
    (build / "init/dnsmasq").rename(build / "init/away")
    assert call(8, rev, start=30)[1] == 5 and live.read_text() == DHCP and not keep.exists()
    (build / "init/away").rename(build / "init/dnsmasq")
    log.unlink()
    r = call(8, rev, start=210, minutes=30, on=0)
    assert r[1] == 0 and 0 < r[4] <= 6 and r[13:20] == b"\0\0\xd2\x01\x2c\0\x1e", r
    assert "dnsmasq reload" in log.read_text() and "wifi" not in log.read_text() and (keep / "dhcp").exists()
    assert call(8, r[5:13])[1] == 3
    # The question belongs to this file. The Wi-Fi part neither shows nor answers it.
    blank = bytes(107)
    for action, result in ((3, 0), (5, 7), (6, 7)):
        w = ask(b"\x01\x36" + ticket + bytes([action, 0]) + blank)
        assert w[1] == result and w[4] == 0
    # The rules against other address servers follow, but only where that service runs.
    follower = build / "init/kahaf-ports"
    follower.write_text(f'#!/bin/sh\necho "ports $*" >> {log}\n')
    follower.chmod(0o755)
    assert call(9)[1] == 0 and not keep.exists() and "ports" not in log.read_text()
    changed = live.read_text()
    (build / "ports.lock").touch()
    assert changed == DHCP.replace("'20'", "'210'").replace("'2h'", "'30m'").replace(
        "\tlist dhcp_option '6,9.9.9.9'\n", "\tlist dhcp_option '6,9.9.9.9'\n\toption ignore '1'\n"), changed
    assert call(8, call(7)[5:13], start=5)[1] == 0 and "ports reload" in log.read_text()
    (build / "ports.lock").unlink()
    end = time.monotonic() + 9
    while keep.exists():
        assert time.monotonic() < end
        time.sleep(.05)
    assert live.read_text() == changed
    # Forms that this page does not write are kept or left out.
    network = base / "config/network"
    for text, seen in ((changed.replace("'30m'", "'infinite'"), b"\0\0"), (changed.replace("'30m'", "'1d'"), b"\x05\xa0"),
                       (changed.replace("'210'", "'abc'"), None)):
        live.write_text(text)
        r = call(7)
        assert r[2] == (seen is not None) and (seen is None or r[18:20] == seen), text
    live.write_text(changed.replace("'30m'", "'infinite'"))
    assert call(8, call(7)[5:13], start=6, minutes=0)[1] == 0 and "infinite" in live.read_text()
    assert call(10)[1] == 0 and "'210'" in live.read_text()
    for address, there in (("10.66.4.1/23", 1), ("10.66.4.1/8", 0), ("10.66.4.1/31", 0), ("bad", 0), ("10.66.4.1/2x", 0)):
        network.write_text(NETWORK.replace("10.66.4.1", address).replace("\toption netmask '255.255.254.0'\n", ""))
        r = call(7)
        assert r[2] == there and (not there or r[20:] == router), address
    network.write_text(NETWORK)
    live.write_text(DHCP)
    uplinks(base, keep, log, ticket, option)
    print("PASS customer DHCP: own pool only, subnet limits, confirmed, late, failed and unusual settings")


def modes(option, log):
    """Plain OpenWrt pauses two services together and changes no other option."""
    saved, ticket = build / "values/kahaf.main.mode", login()

    def call(action, new=0, seen=0):
        return ask(b"\x01\x3a" + ticket + bytes([action, new, seen]))
    log.unlink()
    assert call(20) == b"\0\0\0" and call(22) == call(19) == b"\4"
    assert call(21, 2)[1] == call(21, 1, 2)[1] == 1 and call(21, 0, 1)[1] == 2 and not saved.exists()
    portal = build / "init/kahaf-portal"
    before = portal.read_text()
    portal.write_text("#!/bin/sh\nexit 1\n")
    assert call(21, 1) == b"\0\5\1" and "policy reload" in log.read_text()  # saved, but one service failed
    portal.write_text(before)
    log.unlink()
    assert call(21, 0, 1) == b"\0\0\0" and saved.read_text() == "kahaf\n"
    assert "policy reload" in log.read_text() and "portal reload" in log.read_text()
    option("mode", "other")
    assert call(20)[2] == 0
    option("mode", "kahaf")
    browse("console")
    assert saved.read_text() == "kahaf\n"
    print("PASS plain mode: both services, stale, refused and failed changes")


def histories(option, log):
    """How long usage stays: only sensible limits, and the collector restarts."""
    saved, ticket = build / "values/kahaf.main.traffic_keep", login()

    def call(action, new=0, seen=0):
        return ask(b"\x01\x3a" + ticket + bytes([action, new, seen]))
    log.unlink()
    assert call(14) == b"\0\0\0" and call(13) == call(16) == b"\4"
    for bad in (1, 2, 121, 255):
        assert call(15, bad)[1] == 1, bad
    assert call(15, 12, 6)[1] == 2 and not saved.exists() and "traffic reload" not in log.read_text()
    (build / "pending").write_text("kahaf.main.enabled='0'\n")
    assert call(15, 12)[1] == 3
    (build / "pending").unlink()
    assert call(15, 12) == b"\0\0\x0c" and saved.read_text() == "12\n" and "traffic reload" in log.read_text()
    for text, months in (("3", 3), ("120", 120), ("2", 0), ("121", 0), ("-5", 0), ("6x", 0), ("0012", 0)):
        option("traffic_keep", text)
        assert call(14)[2] == months, text
    option("traffic_keep", "0")
    browse("history")
    assert saved.read_text() == "24\n"
    print("PASS usage history limit: sensible values only, stale and waiting edits")


def lines(option, log):
    """Speed for all customers: two sensible numbers, saved together."""
    saved, tool, ticket = build / "values/kahaf.main.line", build / "tc", login()

    def call(action, down=0, up=0, seen=(0, 0)):
        return ask(b"\x01\x41" + ticket + bytes([action]) + b"".join(n.to_bytes(2, "big") for n in (down, up, *seen)))
    log.unlink(missing_ok=True)
    assert call(24) == b"\0\0\0\0\0\0\0" and call(23) == call(26) == b"\4"
    assert ask(b"\x01\x41" + bytes(64) + b"\x18" + bytes(8)) == b"\2"
    assert call(25, 90, 45)[1] == 4 and not saved.exists()  # The queue program is missing.
    tool.write_text("#!/bin/sh\n")
    tool.chmod(0o755)
    assert call(25, 10000, 45)[1] == call(25, 90, 65535)[1] == 1 and call(25, 90, 45, (1, 0))[1] == 2 and not saved.exists()
    (build / "pending").write_text("kahaf.main.enabled='0'\n")
    assert call(25, 90, 45)[1] == 3
    (build / "pending").unlink()
    assert not log.exists() or "policy reload" not in log.read_text()
    assert call(25, 300, 45) == b"\0\0\x01\x2c\0\x2d\1" and saved.read_text() == "300 45\n" and "policy reload" in log.read_text()
    for text in ("90", "90 45 1", "90  45", " 90 45", "-9 45", "9x 45", "10000 45", "90 10000", "090 45"):
        option("line", text)
        assert call(24)[2:6] == bytes(4), text
    option("line", "0 0")
    browse("line")
    assert saved.read_text() == "90 45\n"
    print("PASS line speed: sensible values only, saved together, missing program and waiting edits")


def restarts(option, log, helper):
    """The plan runs once, on time, only with a set clock and a rested router."""
    clock, saved, ticket = build / "clock", build / "values/kahaf.main.reboot", login()
    (build / "reboot").write_text(f"#!/bin/sh\necho reboot >>{log}\n")
    (build / "reboot").chmod(0o755)
    off, daily, friday = bytes(4), bytes([1, 0, 4, 30]), bytes([2, 5, 4, 30])

    def call(action, new=off, seen=off):
        return ask(b"\x01\x38" + ticket + bytes([action]) + new + seen)

    def count():
        return log.read_text().splitlines().count("reboot") if log.exists() else 0

    def again(seconds):
        """A fresh helper that believes the router has been up this much longer."""
        nonlocal helper
        stop(helper, 0)
        helper = subprocess.Popen([sys.executable, "-c", OFFSET, str(seconds), build / "control-helper", state], env=env)
        processes.append(helper)
        end = time.monotonic() + 10
        while call(11)[1] != 0:
            assert helper.poll() is None and time.monotonic() < end
            time.sleep(.05)
    clock.unlink(missing_ok=True)
    assert call(11) == bytes(7) and call(10) == call(14) == b"\4"
    for bad in (bytes([3, 0, 0, 0]), bytes([1, 7, 0, 0]), bytes([1, 0, 24, 0]), bytes([1, 0, 0, 60])):
        assert call(12, bad)[1] == 1, bad
    assert call(12, daily, friday)[1] == 2 and not saved.exists()
    (build / "pending").write_text("kahaf.main.enabled='0'\n")
    assert call(12, daily)[1] == 3
    (build / "pending").unlink()
    (build / "broken").touch()
    assert call(12, daily)[1] == 5
    (build / "broken").unlink()
    assert call(12, daily) == b"\0\0" + daily + b"\0" and saved.read_text() == "daily 04:30\n"
    assert call(12, friday, daily) == b"\0\0" + friday + b"\0" and saved.read_text() == "5 04:30\n"

    due = 1798151400  # Friday 2026-12-25 04:30 in Dhaka.
    assert time.gmtime(due + 6 * 3600)[:7] == (2026, 12, 25, 4, 30, 0, 4)
    rested, fresh = 86400, 60 - int(time.clock_gettime(time.CLOCK_BOOTTIME))
    assert count() == 0
    for now, up, runs in ((due - 2, rested, 0), (due + 301, rested, 0), (due + 86400, rested, 0),
                          (due, fresh, 0), (due + 299, rested, 1), (due, rested, 1)):
        clock.write_text(str(now))
        before = count()
        again(up)
        time.sleep(.3)
        assert call(11)[6] == 1 and count() - before == runs, (now - due, up, runs)
    assert call(11)[1] == 0 and count() == 2  # Not a second time in the same window.
    option("reboot", "daily 04:30")
    for now, runs in ((due + 86400, 1), (due + 3600, 0)):
        clock.write_text(str(now))
        before = count()
        again(rested)
        time.sleep(.3)
        assert count() - before == runs
    # It wakes up by itself.
    clock.write_text(str(due - 1))
    before = count()
    again(rested)
    clock.write_text(str(due))
    end = time.monotonic() + 5
    while count() == before:
        assert time.monotonic() < end
        time.sleep(.05)
    clock.write_text(str(due + 7200))
    for text in ("daily 4:30", "daily 24:00", "7 04:30", "daily 04:30x", "5", ""):
        option("reboot", text)
        assert call(11)[2] == 0, text
    before = count()
    again(fresh)  # The owner may restart at any time.
    assert call(13)[1] == 0
    end = time.monotonic() + 5
    while count() == before:
        assert time.monotonic() < end
        time.sleep(.05)
    time.sleep(.3)
    assert count() == before + 1
    print("PASS planned restart: on time, once, not without a clock, not soon after a start, and on request")
    option("reboot", "off")
    before = count()
    again(rested)
    browse("restart")
    assert saved.read_text() == "5 05:15\n" and count() == before + 1
    return helper


def flashes(log):
    """A firmware file: only after the password, only one the system takes, only the tested one."""
    ticket, place = login(), build / "lab/run/firmware.bin"
    verdict, tool = build / "sysupgrade-says", build / "sysupgrade"
    kept = build / "firmware"
    # A stand-in for the system's own program. It never gets a way to force.
    tool.write_text(f"""#!/bin/sh
echo "sysupgrade $*" >>{log}
[ "$1" = -T ] && exit $(cat {verdict}.test)
exit $(cat {verdict}.write)
""")
    tool.chmod(0o755)
    for name in ("kahaf", "kahaf-bot"):
        script = build / "init" / name
        script.write_text(f"#!/bin/sh\necho {name} $* >>{log}\n")
        script.chmod(0o755)
    says = lambda test, write: [Path(f"{verdict}.{name}").write_text(str(code)) for name, code in (("test", test), ("write", write))]
    says(0, 1)

    def call(action, more=b"", who=ticket):
        return ask(b"\x01\x69" + who + bytes([action]) + more)

    def put(data, name=place, owner=uid):
        name.write_bytes(data)
        os.chown(name, owner, gid)
    image = os.urandom(300000)
    digest = hashlib.sha256(image).digest()
    nothing = bytes(37)
    assert call(0) == b"\0\0" + nothing and call(0, b"x") == b"\4" and call(0, who=bytes(64)) == b"\2"
    # Without the password nothing goes on, whatever is there.
    put(image)
    for action, more in ((2, b""), (3, b""), (4, digest), (5, b""), (6, b"")):
        assert call(action, more) == b"\4", action
    assert call(1, b"wrong password") == b"\2" and call(3) == b"\4"
    assert call(0) == b"\0\0" + nothing  # The session goes on after a wrong password.
    assert call(1, password.encode()) == b"\0\0" + nothing and not place.exists()
    assert call(3) == b"\0\5" + nothing  # No file.
    for bad in (image[:1000], b""):
        put(bad)
        assert call(3) == b"\0\5" + nothing and not place.exists()
    put(image, owner=0)
    assert call(3) == b"\0\5" + nothing
    (build / "elsewhere").write_bytes(image)
    place.symlink_to(build / "elsewhere")
    assert call(3) == b"\0\5" + nothing and (build / "elsewhere").exists()
    place.unlink(missing_ok=True)
    os.mkfifo(place)
    assert call(3) == b"\0\5" + nothing
    # A file that the system does not take is gone at once.
    says(1, 1)
    put(image)
    assert call(3) == b"\0\1" + nothing and not kept.exists()
    assert call(4, digest) == b"\0\4" + nothing and call(1, password.encode())[1] == 0
    says(0, 1)
    put(image)
    ready = b"\1" + len(image).to_bytes(4, "big") + digest
    assert call(3) == b"\0\0" + ready and not place.exists() and kept.stat().st_mode & 0o777 == 0o700
    assert call(5) == b"\0\0" + nothing and not kept.exists() and call(3) == b"\4"
    # Another checksum, or a file that changed after the test.
    for change in (False, True):
        assert call(1, password.encode())[1] == 0
        put(image)
        assert call(3)[1:] == b"\0" + ready
        if change:
            (kept / "image.bin").write_bytes(image[:-1] + b"x")
        assert call(4, digest if change else bytes(32)) == b"\0\2" + ready
        assert call(4, digest) == b"\4"  # Once for each password.
    # The system does not write: everything runs again.
    assert call(1, password.encode())[1] == 0
    put(image)
    assert call(3)[1:] == b"\0" + ready
    log.unlink()
    copies = len(list(state.glob("backup-*")))
    assert call(4, digest) == b"\0\0\2" + ready[1:]
    assert call(3) == b"\4" and len(list(state.glob("backup-*"))) >= max(1, copies)
    until = time.monotonic() + 15
    while call(0)[2] == 2:
        assert time.monotonic() < until
        time.sleep(.2)
    assert call(0) == b"\0\0\3" + bytes(36) and not kept.exists()
    calls = [line for line in log.read_text().splitlines() if line.startswith(("sysupgrade", "kahaf", "traffic"))]
    assert calls == ["kahaf-bot stop", "traffic stop", "kahaf stop", f"sysupgrade {kept}/image.bin",
                     "kahaf start", "traffic start", "kahaf-bot start"], calls
    print("PASS firmware from the panel: password, foreign, changed and refused files, a failed start")
    says(0, 0)
    log.unlink()
    browse("firmware")
    calls = [line for line in log.read_text().splitlines() if line.startswith("sysupgrade")]
    assert calls == [f"sysupgrade -T {kept}/image.bin", f"sysupgrade {kept}/image.bin"], calls
    assert (kept / "image.bin").stat().st_size > 5 << 20
    shutil.rmtree(kept)  # The file of root, where the test may not remove it later.
    # The first try saved the records. The later ones found them saved and pushed no older backup out.
    assert sorted(p.name for p in state.glob("backup-*")) == ["backup-1", "backup-2"]
    shutil.rmtree(state / "backup-1")
    (state / "backup-2").rename(state / "backup-1")


def previews():
    """The page of one customer in every state, without touching a record."""
    ticket = login()
    conn = sqlite3.connect(db, isolation_level=None)
    saved = conn.execute("SELECT rev,until_day,grace,blocked,credit FROM ledger WHERE id=1 ORDER BY rev DESC LIMIT 1").fetchone()

    def ledger(until, grace, blocked, credit=saved[4]):
        conn.execute("UPDATE ledger SET until_day=?,grace=?,blocked=?,credit=? WHERE id=1 AND rev=?",
                     (until, grace, blocked, credit, saved[0]))

    def call(owner=1, offset=0, ticket=ticket, extra=b""):
        return ask(b"\x01\x39" + ticket + owner.to_bytes(8, "big") + offset.to_bytes(2, "big") + extra)

    def plain(text):  # Bengali has two spellings of one letter in Unicode.
        return unicodedata.normalize("NFC", text)

    def page(kind=1):
        first = call()
        size = int.from_bytes(first[2:4], "big")
        assert len(first) == 1608 and first[:2] == bytes([0, kind]) and size > 1500
        text = first[8:]
        for at in range(1600, size, 1600):
            part = call(offset=at)
            assert part[:8] == first[:8]
            text += part[8:]
        assert not text[size:].strip(b"\0") and call(offset=size) == b"\4"
        return plain(text[:size].decode()), first[4:8]
    assert call(ticket=bytes(64)) == b"\2" and call(extra=b"0") == b"\4" and call(owner=0) == b"\4"
    assert call(owner=2**63) == b"\4" and call(owner=77) == b"\4" and call(offset=65535) == b"\4"
    yesterday = int(time.strftime("%Y%m%d", time.gmtime(time.time() + 6 * 3600 - 86400)))
    try:
        ledger(20991231, 5, 0)
        before = db.read_bytes()
        active, mark = page(0)
        assert plain("ইন্টারনেট চালু আছে") in active and "৳" not in active and db.read_bytes() == before
        ledger(20991231, 5, 1)
        blocked, other = page(3)
        assert plain("সংযোগ বন্ধ আছে") in blocked and "৳" not in blocked and "MAC" not in blocked and mark != other
        ledger(yesterday, 5, 0)
        grace, mark = page()
        assert plain("শেষ সময়") in grace and "<form" not in grace
        assert conn.execute("SELECT count(*) FROM portal_ack").fetchone() == (0,)
        ledger(yesterday, 0, 0)
        expired, other = page()
        assert plain("মেয়াদ শেষ") in expired and mark != other
        ledger(yesterday, 0, 0, 7)
        assert "৳7<" in page()[0] and page()[1] != other  # Parts of two pages differ in their mark.
        browse("preview")
    finally:
        ledger(*saved[1:])
        conn.close()
    print("PASS portal preview: active, blocked, grace and expired page, read only")


def finds():
    """Search in several hundred accounts at once, then take them out again."""
    ticket = login()
    today = time.time() + 6 * 3600
    day = [int(time.strftime("%Y%m%d", time.gmtime(today + 86400 * i))) for i in (-1, 30)]
    conn = sqlite3.connect(db, isolation_level=None)

    def call(text="", state=0, after=0, ticket=ticket):
        r = ask(b"\x01\x45" + ticket + after.to_bytes(8, "big") + bytes([state]) + text.encode())
        if len(r) == 1:
            return r
        assert len(r) == 203 and r[0] == 0 and r[1] <= 25 and r[2] <= 1 and not any(r[3 + 8 * r[1]:])
        return [int.from_bytes(r[i:i + 8], "big") for i in range(3, 3 + 8 * r[1], 8)], bool(r[2])

    def account(id, name="", phone="", until=day[1], grace=0, fee=500, blocked=0):
        conn.execute("INSERT INTO ledger VALUES(?,0,0,0,0,0,0,0,0,?,31,?,?,0,?,0)", (id, until, grace, fee, blocked))
        conn.execute("INSERT INTO customer(id,name,phone,cap) VALUES(?,?,?,2)", (id, name or f"Load {id}", phone))
    letter = "\u09df"  # The same Bengali letter, as one sign or as two.
    try:
        conn.execute("PRAGMA foreign_keys=ON")
        conn.execute("BEGIN IMMEDIATE")
        for id in range(1001, 1301):
            special = {1250: {"name": "মা" + letter + "া"}, 1251: {"name": unicodedata.normalize("NFD", "মা" + letter + "া")},
                       1252: {"name": "RENÉE 01700", "phone": "+8801811"}, 1253: {"phone": "+880 1711-123 456"}, 1254: {"phone": "01912-345678"}, 1260: {"blocked": 1}, 1261: {"fee": 0},
                       1262: {"until": day[0], "grace": 5}}
            account(id, **special.get(id, {"until": day[0]} if id % 10 == 0 else {}))
        conn.execute("UPDATE customer SET retired=1 WHERE id=1299")
        conn.executemany("INSERT INTO device(owner,mac) VALUES(?,?)", [(1280, "02CD00AB1280"), (1280, "02CD00AB1281"), (1281, "02CD00FF1281")])
        conn.execute("COMMIT")
        before = db.read_bytes()
        expired = [id for id in range(1010, 1301, 10) if id not in (1250, 1260)]
        assert call(ticket=bytes(64)) == b"\2" and call(state=7) == b"\4" and call(after=2**63) == b"\4"
        assert call("x" * 120) == b"\4" and call("a\0b") == b"\4" and call("x" * 119) == ([], False)
        assert call()[1] and call()[0][0] == 1
        for text, wanted in (("kh-1234", [1234]), ("#1234", [1234]), ("LOAD 1234", [1234]), ("kh-001", [1]), ("load 1299", []),
                             ("KH-1234", [1234]), ("kh-01234", [1234]), ("kh-", None), ("kh-12340", []), ("kh-1234x", []),
                             ("মা" + letter + "া", [1250, 1251]), (unicodedata.normalize("NFD", letter), [1250, 1251]),
                             ("renée", [1252]), ("RENÉE", [1252]), ("0181", [1252]), ("02:cd:00:ab", [1280]), ("ab-12-8", [1280]),
                             ("02cd00ff1281", [1281]), ("02cd00ff", []), ("%", []), ("' OR 1=1", []),
                             ("01711123456", [1253]), ("01711-123456", [1253]), ("০১৭১১১২৩৪৫৬", [1253]), ("01711\u00a0123", [1253]),
                             ("+880 1912 345", [1254]), ("8801912345678", [1254]), ("load ১২৩৪", [1234]), ("01711%123456", []),
                             ("0171112345x", []), ("9" * 119, []), ("০" * 39, [])):
            if wanted is None:
                assert len(call(text)[0]) == 25 and call(text)[1], text
                continue
            assert call(text) == (wanted, False), (text, call(text))
        # The short form finds the customer, next to the numbers that begin with it.
        assert call("kh-1")[0][0] == 1 and 1 in call("kh-01")[0]
        assert call(state=2) == (expired[:25], True) and call(state=2, after=expired[24]) == (expired[25:], False)
        assert call(state=6) == (sorted(expired + [1262])[:25], True) and call("kh-1262", 5) == ([1262], False)
        assert call(state=1) == ([1260], False) and call(state=3) == ([1261], False) and call("kh-1234", 2) == ([], False)
        # The names for the list of devices: only customers who have one, in parts.
        def names(after=0, ticket=ticket):
            r = ask(b"\x01\x49" + ticket + after.to_bytes(8, "big"))
            if len(r) == 1:
                return r
            assert len(r) == 1611 and r[0] == 0 and r[1] <= 1, r[:9]
            found, at = {}, 2
            while at + 9 <= len(r) and any(r[at:at + 8]):
                id, end = int.from_bytes(r[at:at + 8], "big"), at + 9 + r[at + 8]
                assert id > max([after, *found]) and end <= len(r)
                found[id] = r[at + 9:end].decode()
                at = end
            assert not any(r[at:])
            return found, bool(r[1])
        assert names(ticket=bytes(64)) == b"\2" and names(2**63) == b"\4" and ask(b"\x01\x49" + ticket) == b"\4"
        own = conn.execute("SELECT name FROM customer WHERE id=1").fetchone()[0]
        assert own and names() == ({1: own, 1280: "Load 1280", 1281: "Load 1281"}, False), names()
        assert names(1280) == ({1281: "Load 1281"}, False) and names(1281) == ({}, False)
        assert db.read_bytes() == before
        # The longest names, 128 bytes each. A page ends before the one that does not fit.
        conn.execute("BEGIN IMMEDIATE")
        conn.executemany("UPDATE customer SET name=? WHERE id=?", [("ক" * 42 + f"{id % 100:02}", id) for id in range(1100, 1130)])
        conn.executemany("INSERT INTO device(owner,mac) VALUES(?,?)", [(id, f"02CE00AB{id}") for id in range(1100, 1130)])
        conn.execute("COMMIT")
        everyone, after, pages, more = {}, 0, 0, True
        while more:
            part, more = names(after)
            assert part and pages < 9
            everyone, after, pages = everyone | part, max(part), pages + 1
        assert pages == 3 and everyone == {1: own, 1280: "Load 1280", 1281: "Load 1281",
                                           **{id: "ক" * 42 + f"{id % 100:02}" for id in range(1100, 1130)}}, (pages, everyone)
        browse("names")
        conn.execute("BEGIN IMMEDIATE")
        conn.execute("DELETE FROM device WHERE owner BETWEEN 1100 AND 1129")
        conn.executemany("UPDATE customer SET name=? WHERE id=?", [(f"Load {id}", id) for id in range(1100, 1130)])
        conn.execute("COMMIT")
        before = db.read_bytes()
        browse("find")
        assert db.read_bytes() == before
        browse("crowd")
        wire("rows")
    finally:
        if conn.in_transaction:
            conn.execute("ROLLBACK")
        conn.execute("PRAGMA foreign_keys=OFF")
        for table, id in (("payment_note", "id"), ("audit", "owner"), ("device", "owner"), ("customer", "id"), ("ledger", "id")):
            conn.execute(f"DELETE FROM {table} WHERE {id}>1000")
        assert not conn.execute("PRAGMA foreign_key_check").fetchall()
        conn.close()
    print("PASS search in 300 accounts: name, number, phone, MAC part, state, pages, read only")


def services():
    """The root helper: who may ask, what it may change, and when it refuses."""
    # A stand-in for uci with one file per option. The guest uses the real one.
    values, init, log = build / "values", build / "init", build / "calls"
    values.mkdir()
    init.mkdir()
    (build / "uci").write_text(f"""#!/bin/sh
echo "$*" >>{log}
[ "$1" = -q ] && shift
case "$*" in *wireless*|*dhcp*|*firewall*|*network.*|*' network'|batch) exec {sys.executable} -I {Path(__file__).resolve().parent}/fake_uci.py {build}/uci-root "$@" ;; esac
case "$1" in
get) cat {values}/"$2" 2>/dev/null ;;
changes) cat {build}/pending 2>/dev/null; true ;;
set) [ ! -e {build}/broken ] && echo "${{2#*=}}" >{values}/"${{2%%=*}}" ;;
esac
""")
    for name in ("kahaf-traffic", "kahaf-portal", "kahaf-policy", "dnsmasq", "firewall"):
        (init / name).write_text(f"#!/bin/sh\necho {name.removeprefix('kahaf-')} $* >>{log}\n")
    for path in (build / "uci", *init.iterdir()):
        path.chmod(0o755)

    def option(name, value):
        (values / f"kahaf.main.{name}").write_text(value + "\n")
    option("management", "management")
    option("customer", "customer")
    ticket = login()
    read, change = b"\x01\x30" + ticket + b"\x01", b"\x01\x35" + ticket
    assert ask(read) == b"\0\6\0\0\0"  # No helper: say so.
    for args, who in ((["relative"], {}), ([state], user), ([build], {})):
        assert subprocess.run([build / "control-helper", *args], capture_output=True, timeout=10,
                              **who).returncode == 1
    helper = subprocess.Popen([build / "control-helper", state], env=env)
    processes.append(helper)
    socket_path = build / "control/control.sock"
    until = time.monotonic() + 10
    while ask(read)[1] != 0:
        assert helper.poll() is None and time.monotonic() < until
        time.sleep(.05)
    assert socket_path.stat().st_mode & 0o777 == 0o660 and socket_path.stat().st_uid == 0
    assert subprocess.run([build / "control-helper", state], timeout=10).returncode == 1
    assert ask(read) == b"\0\0\0\5\0"  # The notice page still needs an address.
    # Only the service account may ask. Root itself gets no answer.
    for frame in (b"\x01", b"\x02\x02\x01\x00"):
        s = socket.socket(socket.AF_UNIX, socket.SOCK_SEQPACKET)
        s.settimeout(5)
        s.connect(str(socket_path))
        try:
            s.send(frame)
            assert s.recv(16) == b""
        except (BrokenPipeError, ConnectionResetError):
            pass
        s.close()
    direct = ("import socket,sys\ns=socket.socket(socket.AF_UNIX,socket.SOCK_SEQPACKET)\ns.settimeout(10)\n"
              "s.connect(sys.argv[1])\ns.send(bytes.fromhex(sys.argv[2]))\nprint(s.recv(16).hex())")
    for frame in ("03", "02", "02030100", "02020200", "0202010001", "0101"):
        out = run(sys.executable, "-c", direct, socket_path, frame, capture_output=True, check=True).stdout
        assert out.strip() == b"0001000000", frame
    for body in (b"\3\1\0", b"\2\2\0", b"\2\1\2", b"\2\1"):
        assert ask(change + body) == b"\4", body
    assert ask(b"\x01\x35" + bytes(64) + b"\2\1\0") == b"\2" and ask(b"\x01\x30" + bytes(64) + b"\1") == b"\2"
    log.unlink()
    assert ask(change + b"\1\1\0") == b"\0\4\0\5\0"   # not ready
    assert ask(change + b"\2\0\1") == b"\0\2\0\5\0"   # another value was seen
    (build / "pending").write_text("kahaf.main.enabled='0'\n")
    assert ask(change + b"\2\1\0") == b"\0\3\0\5\1"   # would commit somebody else's change
    (build / "pending").unlink()
    # The same in an open LuCI session. Applied edits leave an empty file, and
    # edits of another configuration do not matter.
    first, second = (build / "luci" / name for name in ("uci-a1b2", "uci-c3d4"))
    first.mkdir(parents=True)
    second.mkdir()
    (first / "kahaf").touch()
    (second / "wireless").write_text("wireless.home.ssid='x'\n")
    assert ask(read) == b"\0\0\0\5\0"
    (second / "kahaf").write_text("kahaf.main.traffic='1'\n")
    assert ask(read) == b"\0\0\0\5\1" and ask(change + b"\2\1\0") == b"\0\3\0\5\1"
    shutil.rmtree(build / "luci")
    (build / "broken").touch()
    assert ask(change + b"\2\1\0") == b"\0\5\0\5\0"
    (build / "broken").unlink()
    assert "revert kahaf" in log.read_text() and "reload" not in log.read_text() and "commit" not in log.read_text()
    log.unlink()
    assert ask(change + b"\2\1\0") == b"\0\0\4\5\0"
    calls = [line for line in log.read_text().splitlines() if " get " not in line and "changes" not in line]
    assert calls == ["-q set kahaf.main.policy=1", "-q commit kahaf", "policy reload"], calls
    assert ask(change + b"\2\0\1") == b"\0\0\0\5\0"
    # Enforcement leads blocked devices to the notice page, so it follows this switch.
    option("customer_address", "10.23.2.1")
    log.unlink()
    assert ask(change + b"\1\1\0") == b"\0\0\2\7\0" and ask(change + b"\1\0\1") == b"\0\0\0\7\0"
    assert [line for line in log.read_text().splitlines() if "reload" in line] == ["policy reload", "portal reload"] * 2
    (values / "kahaf.main.customer_address").unlink()
    option("customer", "management")
    assert ask(read) == b"\0\0\0\0\0"
    option("customer", "customer")
    (init / "kahaf-traffic").write_text("#!/bin/sh\nexit 1\n")
    assert ask(change + b"\0\1\0") == b"\0\5\1\5\0"   # saved, but the service did not start
    assert ask(change + b"\0\0\1")[1] == 5
    print("PASS root helper: one caller, three options, stale, waiting, unready and failed changes")
    (init / "kahaf-traffic").write_text(f"#!/bin/sh\necho traffic $* >>{log}\n")
    modes(option, log)
    browse("system")
    wireless(option, log, helper)
    helper = processes[-1]
    assert (values / "kahaf.main.policy").read_text() == "1\n"
    histories(option, log)
    lines(option, log)
    helper = restarts(option, log, helper)
    flashes(log)
    stop(helper, 0)
    assert not socket_path.parent.exists()
    browse("system_absent")


processes = []
try:
    # Show this namespace's links instead of the caller's.
    subprocess.run(["mount", "-t", "sysfs", "sysfs", "/sys"], check=True, timeout=5)
    ip("link", "set", "lo", "up")
    admin, customer = peer("management", 1), peer("customer", 2)
    # Both links route to this exact address. Only the listener separates them.
    with socket.create_server((address, 9000)):
        assert connects(admin, 9000) and connects(customer, 9000)
    secret = home / "password"
    secret.write_text(password)
    os.chown(secret, uid, gid)
    secret.chmod(0o600)
    run("mkdir", "-m", "700", runtime, check=True)
    # No store: the writer must refuse, and must not create one.
    run("mkdir", "-m", "700", lab / "none", check=True)
    assert run(build / "billing", "service", lab / "none", runtime).returncode == 1
    assert not (lab / "none/billing.db").exists() and not control.exists()
    run(build / "admin", "bootstrap", lab, input=password.encode(), check=True)
    run(build / "admin", "tls-init", lab, address, check=True)
    assert run(build / "billing", "--isolated-writer", state, runtime).returncode == 1
    assert run(build / "httpsd-billing", "management", "customer", address, "setup",
               input=b"0"*32).returncode == 1

    status = lab / "clock-test"
    unset, disciplined = "64", "65"  # STA_UNSYNC, then with STA_PLL as BusyBox ntpd leaves it.
    status.write_text(unset)
    writer = start("billing")
    processes.append(writer)
    # One lock covers both programs, so there is never a second writer.
    for program in ("admin", "billing"):
        assert run(build / program, "service", state, runtime).returncode == 1
    assert run(build / "admin", "recover", state, input=password.encode()).returncode == 1
    for op in range(42, 45):
        assert ask(bytes([1, op]) + bytes(64)) == b"\x02", op
        assert ask(bytes([1, op]) + bytes(65)) == b"\x04", op
    for op in range(25, 31):
        size = 80 if 27 <= op <= 29 else 65
        assert ask(bytes([1, op]) + bytes(size)) == b"\x02", op
        assert ask(bytes([1, op]) + bytes(size + 1)) == b"\x04", op
    for op in range(36, 42):
        assert ask(bytes([1, op]) + bytes(4132)) == b"\x02" and ask(bytes([1, op]) + bytes(63)) == b"\x04", op
    for op, size in ((49, 16), (50, 12), (51, 16), (52, 16)):
        assert ask(bytes([1, op]) + bytes(64 + size)) == b"\x02", op
    # Reports and collection status need a session, with or without records.
    scope = (1).to_bytes(8, "big") + bytes(11)
    for frame in (b"\x01\x05" + bytes(64) + scope, b"\x01\x06" + bytes(64) + scope,
                  b"\x01\x2d" + bytes(64) + b"\x01", b"\x01\x2e" + bytes(64) + b"\x01"):
        assert ask(frame) == b"\x02", frame[1]
        assert ask(frame + b"\x01") == b"\x04", frame[1]
    assert ask(b"\x01\x4a" + login() + b"\1") == b"\6" and ask(b"\x01\x4b" + bytes(56)) == b"\6"
    panel = listen("httpsd-billing")
    processes.append(panel)
    browse("clock")
    status.write_text(disciplined)
    browse("from_luci")
    browse("write")
    assert not (state / "payments-lab.db").exists() and not (state / "ledger-copy").exists()
    assert (state / "backup-1/ledger.db").stat().st_mode & 0o777 == 0o600

    writer.kill()
    writer.wait(timeout=10)
    writer = start("billing")
    processes.append(writer)
    browse("keep")
    browse("signed_out")
    browse("stay")
    browse("trusted")
    trusted()
    browse("typed")
    browse("menu")
    browse("overview")
    browse("access")
    disturbers()
    link_totals()
    nearby()
    probes()
    previews()
    finds()
    services()
    with sqlite3.connect(db.as_uri() + "?mode=ro", uri=True) as conn:
        assert conn.execute("SELECT op,amount FROM ledger WHERE id=1 ORDER BY rev").fetchall() == [
            (0, 0), (1, 1000), (3, 0)]
        assert conn.execute("PRAGMA integrity_check").fetchone() == ("ok",)
    conn.close()
    # The router makes a copy every day and keeps a list of other routers by itself, whenever it gets to it.
    names = sorted({p.name for p in state.iterdir()} - {"conflicts", "daily-1", "daily-2"})
    assert names == [".guard", ".lock", "admin.verifier", "backup-1", "before-restore", "billing.db", "device.epoch",
                     "imported"], names
    deletions()
    browse("cleanup")

    # The same writer follows a usage store that appears, changes and goes.
    records = state / "usage.db"
    run(build / "fill", runtime, "1", check=True)
    run(build / "fill", state, "1234567890", "9876543210", check=True)
    content = records.read_bytes()
    browse("usage")
    browse("totals")
    wire("chart")
    device_totals(records)
    drive_copies()
    usage_hours(records)
    browse("theme")
    run(build / "fill", runtime, "1", check=True)
    lock = sqlite3.connect(records, isolation_level=None)
    lock.execute("BEGIN EXCLUSIVE")
    browse("usage_busy")
    lock.close()
    assert records.read_bytes() == content
    run(build / "fill", runtime, "1", check=True)
    usage_cleanup(records)
    with sqlite3.connect(records.with_name("hours.db")) as conn:
        assert conn.execute("SELECT count(*) FROM hour WHERE day<20260000").fetchone() == (0,)
    conn.close()
    records.with_name("hours.db").unlink()
    records.rename(home / "old.db")
    run(build / "fill", runtime, "1", check=True)
    run(build / "fill", state, "5", "7", check=True)
    browse("usage_replaced")
    records.unlink()
    run(build / "fill", runtime, "3", check=True)
    browse("usage_absent")
    records.symlink_to(home / "old.db")
    browse("usage_absent")
    records.unlink()
    run("cp", "-p", db, records, check=True)  # A private file of another kind.
    browse("usage_absent")
    records.unlink()
    assert writer.poll() is None

    stop(panel, -signal.SIGTERM)
    stop(writer, 0)
    before = db.read_bytes()
    reader, panel = start("admin"), listen("httpsd")
    processes += [reader, panel]
    browse("readonly")
    browse("theme")
    browse("overview")
    link_totals()
    assert db.read_bytes() == before
    stop(panel, -signal.SIGTERM)
    stop(reader, 0)

    # The Database page deleted every copy. The protocol test needs an imported one.
    assert not (state / "imported").exists() and not (state / "backup-2").exists()
    subprocess.run(["cp", "-a", state / "backup-1", state / "imported"], check=True)
    transfers()
    full_storage()

    # A replaced store ends the process, so the supervisor reopens it cleanly.
    writer = start("billing")
    processes.append(writer)
    run("cp", "-p", db, state / "swap", check=True)
    os.replace(state / "swap", db)
    assert ask(b"\x01\x03" + bytes(72)) == b"\x05"
    assert writer.wait(timeout=10) == 1 and not control.exists()
    writer = start("billing")
    processes.append(writer)
    stop(writer, 0)
    assert db.read_bytes() == before

    # Records from a later date than the router clock also pause new ones.
    with sqlite3.connect(db) as conn:
        conn.execute("UPDATE audit SET day=21000101 WHERE owner=1 AND version=1")
    conn.close()
    writer = start("billing")
    processes.append(writer)
    ticket = login()
    state = ask(b"\x01\x29" + ticket)
    assert state[:2] == b"\x00\x02" and int.from_bytes(state[6:], "big") == 21000101
    assert ask(b"\x01\x0e" + ticket + bytes(40)) == b"\x06"
    assert ask(b"\x01\x03" + ticket + bytes(8))[0] == 0
    stop(writer, 0)
    print("PASS packaged billing: single store lock, crash recovery, customer denial and read-only rollback")
finally:
    for process in processes:
        if process.poll() is None:
            process.kill()
            process.wait(timeout=5)
    # Directories of root. The shell script that made the rest is no root in CI.
    for name in ("values", "init", "uci-root", "keep", "control", "net", "radio"):
        shutil.rmtree(build / name, ignore_errors=True)
