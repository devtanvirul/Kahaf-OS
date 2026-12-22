"""Packaged writer and listener on separate management and customer links.

Runs as root in an empty network namespace. Services and Chrome run as the
unprivileged caller. All records are synthetic and removed afterwards.
"""
import os
from pathlib import Path
import secrets
import signal
import socket
import sqlite3
import subprocess
import sys
import time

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
env = {**os.environ, "HOME": str(home), "TZ": "BDT-6", "ASAN_OPTIONS": "detect_leaks=1"}
user = dict(user=uid, group=gid, extra_groups=[], env=env)
password = secrets.token_hex(16)
address = "10.23.1.1"
runtime, state, db = lab / "run", lab / "state", lab / "state/billing.db"
control = runtime / "control.sock"


def ip(*args, ns=None):
    enter = ["nsenter", "-t", str(ns.pid), "-n"] if ns else []
    subprocess.run([*enter, "ip", *args], check=True, timeout=5)


def peer(name, i):
    """One IPv4 link. tests/interfaces.py covers both address families."""
    ns = subprocess.Popen(["unshare", "--net", "sh", "-c", "echo ready; exec sleep 300"],
                          stdout=subprocess.PIPE)
    processes.append(ns)
    assert ns.stdout.readline() == b"ready\n"
    ip("link", "add", name, "type", "veth", "peer", "name", "uplink", "netns", str(ns.pid))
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
            "s.connect(sys.argv[1])\ns.sendall(bytes.fromhex(sys.stdin.read()))\nprint(s.recv(512).hex())")
    out = run(sys.executable, "-c", code, control, input=frame.hex().encode(), capture_output=True)
    return bytes.fromhex(out.stdout.decode()) if not out.returncode else None


def start(program):
    worker = subprocess.Popen([build / program, "service", state, runtime], stdin=subprocess.DEVNULL, **user)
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
                    f"https://{address}:8443", home / "password", step], check=True, timeout=60, env=env)
    # Every step is followed by a fresh proof that the customer link stays closed.
    assert connects(admin, 8443) and not connects(customer, 8443)


processes = []
try:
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

    writer = start("billing")
    processes.append(writer)
    # One lock covers both programs, so there is never a second writer.
    for program in ("admin", "billing"):
        assert run(build / program, "service", state, runtime).returncode == 1
    assert run(build / "admin", "recover", state, input=password.encode()).returncode == 1
    for op in range(25, 31):
        size = 80 if 27 <= op <= 29 else 65
        assert ask(bytes([1, op]) + bytes(size)) == b"\x02", op
        assert ask(bytes([1, op]) + bytes(size + 1)) == b"\x04", op
    # Reports and collection status need a session, with or without records.
    scope = (1).to_bytes(8, "big") + bytes(11)
    for frame in (b"\x01\x05" + bytes(64) + scope, b"\x01\x06" + bytes(64) + scope,
                  b"\x01\x2d" + bytes(64) + b"\x01"):
        assert ask(frame) == b"\x02", frame[1]
        assert ask(frame + b"\x01") == b"\x04", frame[1]
    panel = listen("httpsd-billing")
    processes.append(panel)
    browse("write")
    assert not (state / "payments-lab.db").exists() and not (state / "ledger-copy").exists()
    assert (state / "backup-1/ledger.db").stat().st_mode & 0o777 == 0o600

    writer.kill()
    writer.wait(timeout=10)
    writer = start("billing")
    processes.append(writer)
    browse("reverse")
    with sqlite3.connect(db.as_uri() + "?mode=ro", uri=True) as conn:
        assert conn.execute("SELECT op,amount FROM ledger WHERE id=1 ORDER BY rev").fetchall() == [
            (0, 0), (1, 1000), (3, 0)]
        assert conn.execute("PRAGMA integrity_check").fetchone() == ("ok",)
    conn.close()
    assert sorted(p.name for p in state.iterdir()) == [
        ".lock", "admin.verifier", "backup-1", "before-restore", "billing.db"]

    # The same writer follows a usage store that appears, changes and goes.
    records = state / "usage.db"
    run(build / "fill", runtime, "1", check=True)
    run(build / "fill", state, "1234567890", "9876543210", check=True)
    content = records.read_bytes()
    browse("usage")
    run(build / "fill", runtime, "1", check=True)
    lock = sqlite3.connect(records, isolation_level=None)
    lock.execute("BEGIN EXCLUSIVE")
    browse("usage_busy")
    lock.close()
    assert records.read_bytes() == content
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
    assert db.read_bytes() == before
    stop(panel, -signal.SIGTERM)
    stop(reader, 0)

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
    print("PASS packaged billing: single store lock, crash recovery, customer denial and read-only rollback")
finally:
    for process in processes:
        if process.poll() is None:
            process.kill()
            process.wait(timeout=5)
