"""Sealed copies of the whole setup: made, sent, refused, opened and restored."""
import atexit
import json
import os
import pwd
import shutil
import sqlite3
import stat
import subprocess
import sys
import threading
import time
from pathlib import Path

tmp, node = Path(sys.argv[1]), sys.argv[2]
assert os.geteuid() == 0 and os.readlink("/proc/self/ns/net") != sys.argv[4]
atexit.register(subprocess.run, ["chown", "-R", sys.argv[3], tmp], check=True)
subprocess.run(["ip", "link", "set", "lo", "up"], check=True)
subprocess.run(["mount", "--bind", tmp / "hosts", "/etc/hosts"], check=True)
nobody = pwd.getpwnam("nobody")
root, run, tools, google = tmp / "root", tmp / "run", tmp / "tools", tmp / "google"
helper, clock, mode = tmp / "drive", tmp / "clock", google / "mode"
PASS, SECRET, URL = "পাসওয়ার্ড বারো অক্ষর", "wifi-secret-of-the-owner", "https://script.test/macros/s/AKfycb_made-up-0123456789/exec"
children = []


def tool(name, text):
    (tools / name).write_text("#!/bin/sh\n" + text)
    (tools / name).chmod(0o755)


tools.mkdir()
busybox = shutil.which("busybox")
# The router has the tar of BusyBox. That of this machine may not know -T.
tool("tar", f'[ ! -e {tmp}/tar-fails ] || case "$*" in -xzf*staged/state.tgz*{root}/*) exit 1 ;; esac\n'
     + (f'case "$*" in *" -T "*) exec tar "$@" ;; *) exec {busybox} tar "$@" ;; esac\n' if busybox else 'exec tar "$@"\n'))
tool("reboot", f"echo reboot >> {tmp}/calls\n")
tool("service", f"""echo "$1" >> {tmp}/calls
[ "$1" = start ] || [ ! -e {tmp}/pid ] || {{ kill "$(cat {tmp}/pid)"; rm {tmp}/pid; }}
[ "$1" = stop ] || {{ {helper} serve 2>> {tmp}/log & echo $! > {tmp}/pid; }}
""")
tool("sysupgrade", f"""[ "$*" = -l ] || exit 1
cd {root} && find etc/config etc/kahaf etc/kahaf-drive etc/dropbear etc/passwd etc/shadow etc/group -type f -o -type l | sed 's,^,/,' | sort
""")


def stop():
    subprocess.run([tools / "service", "stop"], check=True)


atexit.register(stop)


def write(path, text, mode=0o600, owner=0):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(text if isinstance(text, bytes) else text.encode())
    path.chmod(mode)
    os.chown(path, owner, nobody.pw_gid if owner else 0)


def fresh(release="25.12.6"):
    """A router after a reset, with a new installation."""
    if root.exists():
        shutil.rmtree(root)
    shutil.rmtree(run, ignore_errors=True)
    for name in ("kahaf", "kahaf-drive", "zerotier", "odd"):
        write(root / "etc/init.d" / name, f"#!/bin/sh\necho {name} $1 >> {tmp}/calls\n", 0o755)
    (root / "etc/rc.d").mkdir()
    (root / "etc/uci-defaults").mkdir()
    write(root / "etc/openwrt_release", f"DISTRIB_ID='OpenWrt'\nDISTRIB_RELEASE='{release}'\n", 0o644)
    write(root / "etc/config/wireless", "option key 'fresh'\n")
    write(root / "etc/config/kahaf", "option enabled '0'\n", 0o644)
    write(root / "etc/passwd", "root:x:0:0\n", 0o644)
    write(root / "etc/group", "root:x:0\n", 0o644)
    write(root / "etc/shadow", "root::0\n")
    write(tmp / "board", "cudy,wr3000s-v1\n", 0o644)
    (tmp / "calls").write_text("")


def ledger(path, customers, owner=nobody.pw_uid):
    path.parent.mkdir(parents=True, exist_ok=True)
    with sqlite3.connect(path) as db:
        db.execute("CREATE TABLE customer(id INTEGER PRIMARY KEY,name TEXT,retired INTEGER NOT NULL DEFAULT 0)")
        db.execute("CREATE TABLE twin(id INTEGER PRIMARY KEY,name TEXT)")
        db.executemany("INSERT INTO customer(name,retired) VALUES(?,?)", [(f"Made-up {i}", i % 5 == 4) for i in range(customers)])
        db.execute("INSERT INTO twin SELECT id,name FROM customer")
    db.close()
    path.chmod(0o600)
    os.chown(path, owner, nobody.pw_gid)


def used():
    """The owner's router as it is now."""
    fresh()
    state = root / "etc/kahaf/state"
    ledger(state / "billing.db", 60)
    ledger(state / "usage.db", 3)
    for name in ("admin.verifier", "telegram.bot", "payqr", "words", "payclaims", "addresses"):
        write(state / name, os.urandom(300), owner=nobody.pw_uid)
    ledger(state / "backup-1/ledger.db", 60)
    write(state / "words.new", "half", owner=nobody.pw_uid)
    write(root / "etc/kahaf/tls/server.key", "TLS KEY", owner=nobody.pw_uid)
    write(root / "etc/config/wireless", f"option key '{SECRET}'\n")
    write(root / "etc/config/kahaf", "option enabled '1'\n", 0o644)
    write(root / "etc/shadow", "root:$1$hash\n")
    write(root / "etc/dropbear/key", b"\0\1\2")
    for name in ("S95kahaf", "S90zerotier"):
        (root / "etc/rc.d" / name).symlink_to("../init.d/" + name[3:])
    for folder in (root / "etc/kahaf", state, state / "backup-1", root / "etc/kahaf/tls"):
        folder.chmod(0o700)
        os.chown(folder, nobody.pw_uid, nobody.pw_gid)


def call(name, **ask):
    r = subprocess.run([helper, "call", name], input=json.dumps(ask).encode(), capture_output=True, timeout=60)
    assert r.returncode == 0 and not r.stderr, r
    return json.loads(r.stdout)


def waits(check, what, limit=25):
    end = time.monotonic() + limit
    while not (found := check()):
        assert time.monotonic() < end, (what, (tmp / "log").read_text()[-2000:])
        time.sleep(.1)
    return found


def files():
    return sorted((google / "drive").iterdir())


def settled():
    state = call("status")
    return None if state["busy"] else state


def again(now=""):
    """Asks for a copy and returns how it ended."""
    mode.write_text(now)
    before = call("status")["tried"]
    time.sleep(1.1)
    assert call("now")["busy"]
    return waits(lambda: (s := settled()) and s["tried"] > before and s, now)


def clean():
    return not (run / "work").exists()


used()
server = subprocess.Popen([node, "tests/drive_google.cjs", google, "8445"])
atexit.register(server.kill)
assert set(json.loads(subprocess.check_output([helper, "list"]))) == {"status", "prepare", "save", "now", "off", "inspect", "drop", "restore"}
for bad in ([], ["call"], ["call", "reset"], ["status"], ["serve"], ["copy", tmp / "x"]):
    assert subprocess.run([helper, *bad], capture_output=True, timeout=10).returncode == 1, bad
assert subprocess.run([helper, "call", "status"], capture_output=True, user=nobody.pw_uid, group=nobody.pw_gid, extra_groups=[]).returncode
assert call("status") == {"on": False, "busy": False, "tried": 0, "last": 0, "size": 0, "trouble": "", "broken": False}
assert call("now") == {"error": "script"} and call("save", url=URL, **{"pass": PASS}) == {"error": "failed"}
key = call("prepare")["key"]
assert len(key) == 64 and call("prepare")["key"] == key
(google / "key").write_text(key)
for url in ("", "http" + URL[5:], URL.replace("script.test", "evil.test"), URL[:-5], URL + "?x=1", URL.replace("/exec", "/../exec"), URL.replace("made", "ma\r\nde"), URL.replace("made", "m" * 400)):
    assert call("save", url=url, **{"pass": PASS}) == {"error": "script"}, url
for bad in ("", "elevenchars", "x" * 257, "অক্ষর"):
    assert call("save", url=URL, **{"pass": bad}) == {"error": "pass"}, bad
assert not (root / "etc/kahaf-drive/config").exists()
print("PASS drive setup: off by default, one key, only Google's address, a passphrase of 12 characters")

# The first copy goes by itself as soon as the clock is right.
before = time.time()
assert call("save", url=URL, **{"pass": PASS})["on"]
waits(lambda: call("status")["trouble"] == "clock", "clock")
assert not files()
clock.touch()
waits(lambda: files(), "first copy", 50)
state = waits(settled, "first")
first = files()[0]
assert state["on"] and not state["trouble"] and before <= state["last"] and state["size"] == first.stat().st_size and clean(), state
sealed = first.read_bytes()
for secret in (SECRET, "Made-up 1", "TLS KEY", key, "cudy", "\x1f\x8b\x08"):
    assert secret.encode("latin-1") not in sealed, secret
config = (root / "etc/kahaf-drive/config")
assert stat.S_IMODE(config.stat().st_mode) == 0o600 and stat.S_IMODE(config.parent.stat().st_mode) == 0o700 and PASS.encode() not in config.read_bytes()
shown = (run / "state").read_text()
assert key not in shown and "script" not in shown and stat.S_IMODE((run / "state").stat().st_mode) == 0o644
ask = [json.loads(one) for one in (google / "requests").read_text().splitlines()]
assert [one[:2] for one in ask] == [["POST", "script.test"], ["GET", "answers.test"]] and ask[0][2] == URL[19:], ask
assert set(ask[0][3]) == {"host", "user-agent", "content-type", "content-length", "connection"} and key not in json.dumps(ask)
print("PASS drive copy: sealed on the router, no secret in the file, confirmed by its checksum, nothing readable left behind")

# Whatever goes wrong is told apart, and the last good copy stays known.
last = state["last"]
for now, why in (("signin", "signin"), ("elsewhere", "script"), ("gone", "script"), ("error", "net"), ("silent", "net"),
                 ("otherkey", "key"), ("lie", "answer"), ("page", "answer")):
    state = again(now)
    assert state["trouble"] == why and state["last"] == last and clean(), (now, state)
(tmp / "roots.crt").write_bytes((google / "strange.crt").read_bytes())
assert again()["trouble"] == "trust"
(tmp / "roots.crt").write_bytes((google / "google.crt").read_bytes())
board = (tmp / "board").read_text()
(tmp / "board").write_text("")
assert again()["trouble"] == "copy"
(tmp / "board").write_text(board)
# It tries again without being asked.
count = len(files())
mode.write_text("")
waits(lambda: len(files()) > count and settled() and not call("status")["trouble"], "retry")
print("PASS drive trouble: sign-in, address, key, certificate, silence and a false answer are told apart, and it tries again")

# The part that speaks to the internet has no rights and only the sealed file.
mode.write_text("slow")
time.sleep(1.1)
call("now")


def sender():
    parent = (tmp / "pid").read_text().strip()
    for one in Path("/proc").glob("[0-9]*"):
        try:
            if (one / "stat").read_text().rsplit(")", 1)[1].split()[1] == parent and f"Uid:\t{nobody.pw_uid}\t{nobody.pw_uid}" in (one / "status").read_text():
                return one
        except OSError:
            pass


one = waits(sender, "sender")
status = (one / "status").read_text()
assert "NoNewPrivs:\t1" in status and "CapEff:\t0000000000000000" in status and "Groups:\t \n" in status.replace("Groups:\t\n", "Groups:\t \n"), status
assert sorted(p.name for p in (run / "work").iterdir()) == ["sealed"]
waits(settled, "slow")
mode.write_text("")
print("PASS drive sender: an account without rights")

# A half day without a copy is made up for, one with a copy is not.
HALF, OFFSET = 43200, 33000


def restart_with(last):
    stop()
    (root / "etc/kahaf-drive/last").write_text(f"{last} 1000\n")
    (run / "state").unlink(missing_ok=True)
    count = len(files())
    subprocess.run([tools / "service", "start"], check=True)
    time.sleep(3.5)
    return len(files()) - count


now = int(time.time())
slot = (now - OFFSET) // HALF * HALF + OFFSET
if slot + HALF - now > 30:
    assert restart_with(slot) == 0 and restart_with(now) == 0
assert restart_with(slot - 1) == 1 and restart_with(now + 90000) == 1
assert time.strftime("%H:%M", time.gmtime(slot + 6 * 3600)) in ("03:10", "15:10")
print("PASS drive schedule: 03:10 and 15:10 in Dhaka, once each, and made up for after a break")

# A copy while the records change: whole entries or none.
going = True


def busy():
    n = 1000
    with sqlite3.connect(root / "etc/kahaf/state/billing.db", timeout=10) as db:
        while going:
            n += 1
            with db:
                db.execute("INSERT INTO customer(id,name) VALUES(?,'x')", (n,))
                db.execute("INSERT INTO twin VALUES(?,'x')", (n,))
    db.close()


writer = threading.Thread(target=busy)
writer.start()
state = again()
going = False
writer.join()
assert not state["trouble"], state
moving = files()[-1].read_bytes()
# Without Google, by hand.
r = subprocess.run([helper, "copy", tmp / "by-hand"], capture_output=True, text=True)
assert r.returncode == 0 and clean(), (r, call("status"))


def content(where):
    return {str(one.relative_to(where)): (one.read_bytes(), stat.S_IMODE(one.stat().st_mode), one.stat().st_uid) for one in sorted(where.rglob("*"))
            if one.is_file() and not one.is_symlink()}


def open_folders():
    """Other accounts need to get into these, ubus and DNS for example."""
    return {str(one.relative_to(root)): stat.S_IMODE(one.stat().st_mode) for one in [root, *root.rglob("*")]
            if one.is_dir() and not str(one.relative_to(root)).startswith(("etc/kahaf", "etc/dropbear"))}


stop()
mine = content(root)
customers = sqlite3.connect(root / "etc/kahaf/state/billing.db").execute("SELECT count(*) FROM customer WHERE retired=0").fetchone()[0]


def give(data):
    write(run / "upload", data)


def inspect(data, passphrase=PASS):
    give(data)
    reply = call("inspect", **{"pass": passphrase})
    assert (run / "upload").exists() == (reply.get("error") == "pass") and ("error" not in reply) == (run / "staged").exists(), reply
    return reply


# Another router, or this one after a reset.
fresh()
call("status")
hand = (tmp / "by-hand").read_bytes()
assert call("inspect", **{"pass": PASS}) == {"error": "file"} and call("restore", made=1) == {"error": "file"}
assert inspect(hand, "another passphrase")["error"] == "pass"
assert call("inspect", **{"pass": PASS})["customers"] == customers  # The upload is still there.
for bad, why in ((b"", "file"), (b"PK" * 100, "file"), (hand[:-1], "damaged"), (hand + b"x", "damaged"), (hand[:-20] + bytes([hand[-20] ^ 1]) + hand[-19:], "pass" if len(hand) < 65600 else "damaged"),
                 (hand[:10] + bytes([hand[10] ^ 1]) + hand[11:], "pass")):
    assert inspect(bad)["error"] == why, why
(tmp / "board").write_text("cudy,wr3000e-v1\n")
assert inspect(hand)["error"] == "router"
fresh("25.12.5")
call("status")
assert inspect(hand)["error"] == "newer"
assert content(root / "etc/config")["wireless"][0] == b"option key 'fresh'\n"
fresh("25.12.10")
call("status")
assert "error" not in inspect(hand)  # 10 is later than 6.
with_changes = inspect(moving)
call("restore", made=with_changes["made"])
waits(lambda: "reboot" in (tmp / "calls").read_text(), "restore of the moving one")
with sqlite3.connect(root / "etc/kahaf/state/billing.db") as db:
    assert db.execute("SELECT count(*) FROM customer").fetchone() == db.execute("SELECT count(*) FROM twin").fetchone()
    assert db.execute("SELECT count(*) FROM customer WHERE id NOT IN (SELECT id FROM twin)").fetchone()[0] == 0
    assert db.execute("PRAGMA integrity_check").fetchone()[0] == "ok"
db.close()
print("PASS drive file: a wrong passphrase, a changed byte, another router and a newer version are refused, entries are whole")

fresh()
ledger(root / "etc/kahaf/state/billing.db", 5)
call("status")
file = inspect(hand)
assert file["customers"] == customers and file["here"] == 4 and file["version"] == "0.69.0", file
assert call("status")["staged"]["made"] == file["made"] and call("restore", made=file["made"] + 1) == {"error": "file"}
assert "staged" not in call("drop") and call("restore", made=file["made"]) == {"error": "file"}
# It cannot be written completely: the router goes back to what it had.
held = content(root)
inspect(hand)
(tmp / "tar-fails").touch()
call("restore", made=file["made"])
waits(lambda: call("status")["broken"], "broken")
(tmp / "tar-fails").unlink()
back = {name: value for name, value in content(root).items() if not name.startswith("etc/kahaf-before/")}
assert back == held and "reboot" not in (tmp / "calls").read_text() and (tmp / "calls").read_text().endswith("kahaf-drive start\n"), (set(back) ^ set(held))
inspect(hand)
rights = open_folders()
assert rights["etc"] == 0o755, rights
(tmp / "calls").write_text("")
assert call("restore", made=file["made"]) == {"restoring": True}
waits(lambda: "reboot" in (tmp / "calls").read_text(), "restore")
assert (tmp / "calls").read_text().splitlines() == ["kahaf-drive stop", "kahaf stop", "reboot"]
assert open_folders() == rights, open_folders()
assert stat.S_IMODE((root / "etc/dropbear").stat().st_mode) == 0o755  # Was missing here.
now = content(root)
left_out = {name for name in mine if name.startswith(("etc/kahaf/state/backup-1/", "etc/init.d/")) or name in ("etc/kahaf/state/words.new", "etc/openwrt_release")}
for name in mine.keys() - left_out:
    if name.endswith(".db"):
        assert now[name][1:] == mine[name][1:], name
    else:
        assert now[name] == mine[name], name
assert not (root / "etc/kahaf/state/words.new").exists() and not (root / "etc/kahaf/state/backup-1").exists()
with sqlite3.connect(root / "etc/kahaf/state/usage.db") as db:
    assert db.execute("SELECT count(*) FROM customer").fetchone()[0] == 3
db.close()
later = (root / "etc/uci-defaults/10_kahaf_services").read_text()
assert "/etc/init.d/zerotier enable" in later and "/etc/init.d/odd disable" in later and later.endswith("exit 0\n")
with sqlite3.connect(root / "etc/kahaf-before/kahaf/state/billing.db") as db:
    assert db.execute("SELECT count(*) FROM customer").fetchone()[0] == 5
db.close()
assert stat.S_IMODE((root / "etc/kahaf-before").stat().st_mode) == 0o700 and not (run / "staged").exists()
# The copies go on by themselves after the restart, with the same script.
shutil.rmtree(run)
count = len(files())
(root / "etc/kahaf-drive/last").write_text("1 1\n")
subprocess.run([tools / "service", "start"], check=True)
waits(lambda: len(files()) > count, "copies go on")
waits(settled, "copies go on")
print("PASS drive restore: everything as it was, the old state kept aside and put back after a failure, copies go on")

# Changing the address keeps the passphrase, and off forgets all of it.
# The imitated Drive keeps one file for a name, and a name holds the second.
time.sleep(1.1)
count = len(files())
assert call("save", url=URL, **{"pass": ""})["on"]
waits(lambda: len(files()) > count and settled(), "after a change")
assert call("off")["on"] is False and not list((root / "etc/kahaf-drive").iterdir()) and clean()
assert subprocess.run([helper, "serve"], timeout=10).returncode == 1
print("PASS drive off: no address, key or passphrase stays")
