"""Records through an upgrade and back. Started by upgrade.sh as root in a
network and mount namespace of its own."""
import hashlib
import os
from pathlib import Path
import secrets
import shutil
import signal
import sqlite3
import subprocess
import sys
import tarfile
import time

build = Path(sys.argv[1])
uid, gid = (int(v) or 41873 for v in sys.argv[2:4])
user = dict(user=uid, group=gid, extra_groups=[], env={**os.environ, "HOME": "/", "TZ": "BDT-6"})
router = build / "router"  # Stands for the root of the router.
kahaf, password = router / "etc/kahaf", secrets.token_hex(16)
COUNT, processes = 62, []


def until(check, what, seconds=20):
    end = time.monotonic() + seconds
    while not check():
        assert time.monotonic() < end, what
        time.sleep(.1)


class Panel:
    """The programs of one version on the records, as after a start of the router."""
    def __init__(self, version):
        # The runtime directory is in RAM and always new.
        self.run = build / "run"
        shutil.rmtree(self.run, ignore_errors=True)
        self.run.mkdir(0o700)
        os.chown(self.run, uid, gid)
        self.all = [subprocess.Popen([build / version / "billing", "service", kahaf / "state", self.run, "br0", "br0", "wan0"], **user)]
        until((self.run / "control.sock").exists, version)
        self.all.append(subprocess.Popen([build / version / "traffic", "br0", kahaf / "state", self.run], env=user["env"], stderr=subprocess.DEVNULL))
        processes.extend(self.all)
        self.ticket = b""
        reply = self.ask(1, password.encode())
        assert reply[0] == 0, "the old password is not accepted"
        self.ticket = reply[1:]

    def ask(self, code, body=b""):
        script = ("import socket,sys\ns=socket.socket(socket.AF_UNIX,socket.SOCK_SEQPACKET)\ns.settimeout(20)\n"
                  "s.connect(sys.argv[1])\ns.sendall(bytes.fromhex(sys.argv[2]))\nprint(s.recv(9000).hex())")
        r = subprocess.run([sys.executable, "-I", "-c", script, self.run / "control.sock", (bytes([1, code]) + self.ticket + body).hex()],
                           check=True, capture_output=True, text=True, timeout=25, **user)
        return bytes.fromhex(r.stdout)

    def backup(self):
        reply = self.ask(25, b"\1")
        assert reply[0] == 0, reply

    def restore(self, slot):
        review = self.ask(26, bytes([slot]))
        assert review[0] == 0, review
        assert self.ask(27, review[1:17])[0] == 0

    def stop(self):
        for p in self.all:
            p.send_signal(signal.SIGTERM)
        for p in self.all:
            assert p.wait(timeout=20) == 0, p.args[0]


def records_of(path):
    out = {}
    with sqlite3.connect(f"file:{path}?mode=ro", uri=True, timeout=10) as conn:
        assert conn.execute("PRAGMA integrity_check").fetchall() == [("ok",)] and not conn.execute("PRAGMA foreign_key_check").fetchall()
        for kind, table, sql in conn.execute("SELECT type,name,sql FROM sqlite_master ORDER BY type,name").fetchall():
            out[kind, table] = sql
            if kind == "table":
                out[table,] = sorted(map(repr, conn.execute(f'SELECT * FROM "{table}"')))
    conn.close()
    return out


def records(path=None):
    """Every row of every table, the structure and the checks of both stores."""
    return {(name, *key): rows for name in ("billing.db", "usage.db") for key, rows in records_of((path or kahaf / "state") / name).items()}


# The marks where the collector goes on counting. They move with every reading.
MOVING = {"usage_cursor", "usage_source"}


def same(before, after, what):
    lost = [k for k in before if k not in after]
    changed = [k for k in before if k in after and (before[k] != after[k] if k[-1] not in MOVING or len(k) > 2 else len(before[k]) != len(after[k]))]
    assert not lost and not changed, (what, lost, changed, [(before[k][:2], after[k][:2]) for k in changed])
    return [k for k in after if k not in before]


def files():
    """Everything else that is private: password, certificate, settings."""
    return {str(p.relative_to(router)): (hashlib.sha256(p.read_bytes()).hexdigest(), p.stat().st_mode, p.stat().st_uid, p.stat().st_gid)
            for p in sorted(kahaf.rglob("*")) if p.is_file() and p.name not in (".lock", ".guard") and not (p.parent.name == "state" and p.name.startswith(("billing.db", "usage.db")))}


def sysupgrade(keep):
    """What stays with "Keep settings": the listed paths in an archive, on an empty disk."""
    archive = build / "sysupgrade.tgz"
    listed = [Path(line.strip().lstrip("/")) for line in (build / keep).read_text().splitlines() if line.strip().startswith("/")]
    with tarfile.open(archive, "w:gz") as tar:
        for one in listed:
            if (router / one).exists():
                tar.add(router / one, one)
    shutil.rmtree(router)
    router.mkdir()
    # The router unpacks as root, with owners and modes.
    subprocess.run(["tar", "-xzpf", archive, "-C", router], check=True)


def summary(panel):
    """What the owner sees first: all accounts, counted by the running program."""
    with sqlite3.connect(f"file:{kahaf / 'state/billing.db'}?mode=ro", uri=True) as conn:
        found = (conn.execute("SELECT count(*) FROM customer").fetchone()[0], conn.execute("SELECT count(*) FROM device WHERE mac IS NOT NULL").fetchone()[0],
                 conn.execute("SELECT count(*),sum(amount) FROM ledger").fetchone())
    conn.close()
    pages, after = 0, 0
    while True:
        reply = panel.ask(3, after.to_bytes(8, "big"))
        if reply[0] or not int.from_bytes(reply[1:9], "big"):
            break
        after = int.from_bytes(reply[1:9], "big")
        pages += 1
        assert pages <= COUNT
    return found, pages


try:
    subprocess.run(["ip", "link", "add", "br0", "type", "bridge"], check=True)
    subprocess.run(["ip", "link", "add", "wan0", "type", "veth", "peer", "name", "wan1"], check=True)
    for name in ("br0", "wan0"):
        subprocess.run(["ip", "link", "set", name, "up"], check=True)
    kahaf.mkdir(parents=True)
    os.chown(kahaf, uid, gid)
    kahaf.chmod(0o700)
    subprocess.run([build / "old/admin", "bootstrap", kahaf], input=password.encode(), check=True, **user)
    subprocess.run([build / "old/admin", "tls-init", kahaf, "192.168.1.1"], check=True, **user)
    subprocess.run([build / "customers", kahaf / "state/billing.db", str(COUNT)], check=True, **user)
    panel = Panel("old")
    until((kahaf / "state/usage.db").exists, "usage")
    panel.stop()
    day = lambda back: int(time.strftime("%Y%m%d", time.gmtime(time.time() + 21600 - 86400 * back)))
    with sqlite3.connect(kahaf / "state/usage.db") as conn:
        with sqlite3.connect(kahaf / "state/billing.db") as own:
            devices = own.execute("SELECT id,owner FROM device WHERE mac IS NOT NULL").fetchall()
        for back in range(1, 90):
            sums = {}
            for device, owner in devices:
                down = (owner * 7919 + device * 104729 + back * 31337) % 2900 * 10**6
                conn.execute("INSERT INTO usage_daily VALUES(?,?,?,?,?)", (day(back), owner, device, down // 9, down))
                sums[owner] = [a + b for a, b in zip(sums.get(owner, (0, 0)), (down // 9, down))]
            conn.executemany("INSERT INTO usage_daily VALUES(?,?,0,?,?)", [(day(back), o, *v) for o, v in sums.items()])
    conn.close()

    panel = Panel("old")
    shown = summary(panel)
    assert shown[0][0] == COUNT and shown[1] >= 60, shown
    panel.backup()
    panel.stop()
    before, private = records(), files()
    assert len(before["billing.db", "ledger"]) > 120 and len(before["usage.db", "usage_daily"]) > 5000
    print(f"PASS 0.54.0 with {COUNT} customers, {shown[0][1]} devices, {len(before['billing.db', 'ledger'])} account entries and "
          f"{len(before['usage.db', 'usage_daily'])} rows of data usage")

    sysupgrade("old.keep")
    assert files() == private and same(before, records(), "archive") == []
    print("PASS the archive of 0.54.0 keeps every record, the password, the certificate, owners and modes")

    for again in ("first start", "restart", "second upgrade"):
        if again == "second upgrade":
            sysupgrade("new.keep")
        panel = Panel("new")
        assert summary(panel) == shown, again
        assert panel.ask(77, bytes([1, 0, 0, 0, 0, 0]))[0] == 0
        if again == "restart":
            assert panel.ask(77, bytes([2, 0, 5, 0, 120, 15]))[0] == 0
        time.sleep(3)
        if again == "second upgrade":
            assert panel.ask(77, bytes([1, 0, 0, 0, 0, 0]))[1:] == bytes([0, 5, 0, 120, 15, 0])
        panel.stop()
        added = same(before, records(), again)
        now = files()
        # The copy that this version makes once a day has the same records. The password and the certificate are not in it.
        own = {k for k in now if "/daily-" in f"/{k}"}
        assert len(own) == 1 and records_of(router / own.pop()) == {k[1:]: v for k, v in before.items() if k[0] == "billing.db"}, now
        assert not added and {k: v for k, v in now.items() if "monitor" not in k and "daily-" not in k} == private, (again, added)
    print("PASS this version: first start, restart and a second upgrade change no record, no table and no file, and keep its own settings")

    # The old backup from before the upgrade, after damage to today's records.
    with sqlite3.connect(kahaf / "state/billing.db") as conn:
        conn.execute("UPDATE customer SET name='Wrong'")
    conn.close()
    panel = Panel("new")
    panel.restore(1)
    panel.stop()
    same({k: v for k, v in before.items() if k[0] == "billing.db"}, records(), "restore")
    print("PASS a backup made by 0.54.0 restores every account")

    panel = Panel("old")
    assert summary(panel) == shown
    panel.stop()
    same(before, records(), "downgrade")
    panel = Panel("new")
    assert summary(panel) == shown
    panel.stop()
    same(before, records(), "forward again")
    print("PASS back to 0.54.0 and forward again: same records, the setting file is ignored")

    # A guest code is one more row in a table that 0.54.0 has too.
    panel = Panel("new")
    owner = (7).to_bytes(8, "big")
    assert panel.ask(79, owner + b"RAHIM\0") == b"\0\1" and panel.ask(78, bytes(8))[:17] == b"\0\1\0" + owner + b"RAHIM\0"
    panel.backup()
    panel.stop()
    coded = records()
    assert len(coded["billing.db", "portal_ack"]) == len(before["billing.db", "portal_ack"]) + 1
    same({k: v for k, v in before.items() if k[1] != "portal_ack"}, coded, "guest code")
    panel = Panel("old")
    assert summary(panel) == shown
    panel.restore(1)
    panel.stop()
    same(coded, records(), "guest code in 0.54.0")
    panel = Panel("new")
    assert panel.ask(78, bytes(8))[1] == 1 and panel.ask(79, owner + bytes(6)) == b"\0\1" and panel.ask(78, bytes(8)) == bytes(1403)
    panel.stop()
    same(before, records(), "guest code removed")
    print("PASS a guest code survives 0.54.0 and its restore, changes no other record and leaves nothing behind")

    # A full disk: nothing new is saved, nothing old is lost.
    small = build / "small"
    small.mkdir()
    subprocess.run(["mount", "-t", "tmpfs", "-o", "size=16m,mode=755", "tmpfs", small], check=True)
    subprocess.run(["cp", "-a", router, small / "router"], check=True)
    kept, kahaf = kahaf, small / "router/etc/kahaf"
    with (small / "fill").open("wb", buffering=0) as fill:  # A buffer would fail once more when it closes.
        try:
            while True:
                fill.write(bytes(4096))
                fill.flush()
        except OSError:
            pass
    panel = Panel("new")
    assert summary(panel) == shown
    assert panel.ask(79, owner + b"RAHIM\0") == b"\7"
    assert panel.ask(77, bytes([2, 0, 9, 0, 120, 15])) != b"\0" and panel.ask(77, bytes([1, 0, 0, 0, 0, 0]))[0] == 0
    panel.stop()
    same(before, records(), "full disk")
    kahaf = kept
    print("PASS full disk: the panel starts, reads everything and refuses to save, no record is lost")

    # What only this version knows: a card, corrected details of a payment and a name of a device.
    panel = Panel("new")
    number = lambda value, size: int(value).to_bytes(size, "big")
    with sqlite3.connect(f"file:{kahaf / 'state/billing.db'}?mode=ro", uri=True) as conn:
        paid = conn.execute("SELECT id,rev,day FROM ledger WHERE op=1 ORDER BY id,rev LIMIT 1").fetchone()
    conn.close()
    texts = [t.encode() for t in ("AP 1", "", "", "note")]
    card = b"\1" + number(7, 8) + number(0, 8) + b"\1" + b"".join(number(len(t), 1 if i < 3 else 2) for i, t in enumerate(texts)) + b"".join(texts)
    edit = b"\2" + number(paid[0], 8) + number(paid[1], 8) + number(0, 8) + number(paid[2], 4) + b"\2\0\3bad"
    for one in (card, edit, b"\3" + bytes([2, 0, 0, 0, 0, 1]) + b"Roof"):
        assert panel.ask(107, b"\0\0\1" + one) == b"\0\1"
    assert panel.ask(107, b"\0\0\1" + card) == b"\0\2"  # Somebody else was first.
    assert panel.ask(106, bytes(8))[:11] == b"\0\1\0" + number(7, 8)
    panel.backup()
    panel.stop()
    noted = records()
    assert {k[-1] for k in same(before, noted, "notes") if len(k) == 2} == {"customer_card", "receipt_edit", "device_label"}
    panel = Panel("old")
    assert summary(panel) == shown
    panel.stop()
    same(noted, records(), "notes in 0.54.0")
    panel = Panel("new")
    panel.restore(1)
    panel.stop()
    same({k: v for k, v in noted.items() if k[0] == "billing.db"}, records(), "notes restored")
    print("PASS notes, corrected receipts and device names survive 0.54.0 and a restore, and change no older record")
finally:
    for p in processes:
        if p.poll() is None:
            p.kill()
            p.wait(timeout=5)
    subprocess.run(["umount", build / "small"], check=False, stderr=subprocess.DEVNULL)
    for name in ("router", "run"):  # They belong to root and to the panel, not to the caller.
        shutil.rmtree(build / name, ignore_errors=True)
