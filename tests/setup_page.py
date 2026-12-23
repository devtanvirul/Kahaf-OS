"""Owner setup from LuCI: certificate, one-time code, password and recovery."""
import atexit
import gzip
import hashlib
import json
import os
import pwd
import signal
import socket
import ssl
import subprocess
import sys
import threading
import time
from pathlib import Path

tmp = Path(sys.argv[1])
assert os.geteuid() == 0 and os.readlink("/proc/self/ns/net") != sys.argv[3]
# The shell that called this removes the folder, without root rights in CI.
atexit.register(subprocess.run, ["chown", "-R", sys.argv[2], tmp], check=True)
ADDRESS = "10.23.1.1"
private, calls, clock = tmp / "private", tmp / "calls", tmp / "clock"
nobody = pwd.getpwnam("nobody")


def sh(*args):
    subprocess.run(args, check=True, timeout=10)


for name, address in (("own", ADDRESS), ("client", "10.23.2.1")):
    sh("ip", "link", "add", name, "type", "veth", "peer", "name", "far" + name)
    sh("ip", "address", "add", address + "/24", "dev", name)
    sh("ip", "link", "set", name, "up")
    sh("ip", "link", "set", "far" + name, "up")
sh("ip", "link", "set", "lo", "up")
options = {"management": "own", "customer": "client", "address": ADDRESS}


def choose(**changes):
    lines = [f"\toption {k} '{v}'" for k, v in {**options, **changes}.items()]
    (tmp / "root/config/kahaf").write_text("\n".join(["config service 'main'", *lines]) + "\n")


def option(key):
    r = subprocess.run([tmp / "uci", "-q", "get", key], capture_output=True, text=True, timeout=10)
    return "" if r.returncode else r.stdout.strip()


# The uci commands of the helper. The guest test has the real program.
for name in ("config", "staged"):
    (tmp / "root" / name).mkdir(parents=True)
(tmp / "uci").write_text(f"""#!/bin/sh
[ "$1" = -q ] || exit 1
case "$2 $3" in
    'show network') cat {tmp}/networks ;;
    'get kahaf.main.'*|'get zerotier.'*|'show zerotier'|'changes kahaf'|'changes zerotier'|'batch ')
        exec {sys.executable} -I {Path(__file__).resolve().parent}/fake_uci.py {tmp}/root "$@" ;;
    *) echo "unexpected $*" >> {calls}; exit 1 ;;
esac
""")
(tmp / "networks").write_text("network.loopback=interface\nnetwork.lan=interface\nnetwork.lan.device='own'\n"
                              "network.wan=interface\nnetwork.wan.password='secret=interface'\nnetwork.@device[0]=device\n")
(tmp / "services").mkdir()
for name in ("kahaf", "kahaf-https", "kahaf-tunnel"):
    (tmp / "services" / name).write_text(f"#!/bin/sh\necho {name} \"$*\" >> {calls}\n")
    (tmp / "services" / name).chmod(0o755)
(tmp / "uci").chmod(0o755)
choose()
calls.touch()


def call(name, stdin=b"{}"):
    r = subprocess.run([tmp / "setup", "call", name], input=stdin, capture_output=True, timeout=40)
    assert r.returncode == 0 and not r.stderr, r
    return json.loads(r.stdout)


def error(name, why):
    assert call(name) == {"error": why}, name


def waits(check, what, limit=15):
    end = time.monotonic() + limit
    while not check():
        assert time.monotonic() < end, what
        time.sleep(.1)


def submit(code, password, route):
    body = password.encode()
    context = ssl.create_default_context(cadata=(private / "tls/server.crt").read_text())
    with socket.create_connection((ADDRESS, 8443), timeout=10) as raw:
        with context.wrap_socket(raw, server_hostname=ADDRESS) as tls:
            tls.sendall(f"POST /api/{route} HTTP/1.1\r\nHost: {ADDRESS}:8443\r\nOrigin: https://{ADDRESS}:8443\r\n"
                        f"Content-Type: application/octet-stream\r\nContent-Length: {len(body)}\r\n"
                        f"X-Kahaf-Code: {code}\r\n\r\n".encode() + body)
            answer = b""
            while part := tls.recv(4096):
                answer += part
    return int(answer.split()[1])


def closed(result):
    waits(lambda: call("status")["window"] == result, result)
    return calls.read_text().splitlines()


helper = tmp / "setup"
assert json.loads(subprocess.check_output([helper, "list"])) == {
    name: {} for name in ("status", "certificate", "renew", "password", "recover", "cancel", "remote", "join", "leave")}
for bad in ([], ["call"], ["call", "reset"], ["call", "status", "extra"], ["status"]):
    assert subprocess.run([helper, *bad], capture_output=True, timeout=10).returncode == 1, bad
assert subprocess.run([helper, "call", "status"], capture_output=True, timeout=10,
                      user=nobody.pw_uid, group=nobody.pw_gid, extra_groups=[]).returncode != 0

# Nothing is there yet and a question changes nothing.
state = call("status")
assert state == {"clock": False, "owner": False, "serving": False, "remote": False,
                 "tunnel": {"installed": False, "joined": False, "node": "", "address": ""}, "window": "", "left": 0,
                 "addresses": [{"device": "own", "address": ADDRESS}, {"device": "client", "address": "10.23.2.1"}],
                 "devices": state["devices"], "networks": ["lan", "wan"]}, state
assert {"own", "client"} <= set(state["devices"]) and "lo" not in state["devices"] and not private.exists()
for name in ("certificate", "renew", "password", "recover"):
    error(name, "clock")
clock.touch()
error("cancel", "closed")
for change in ({"address": ""}, {"address": "10.23.1.9"}, {"address": "8.8.8.8"}, {"customer": "own"}, {"customer": "gone"},
               {"management": "client"}, {"management": "own;id"}, {"customer": ""}):
    choose(**change)
    error("certificate", "network")
    error("password", "network")
choose()
error("password", "certificate")
error("renew", "missing")
assert not private.exists() and not calls.read_text()

# The certificate belongs to the unprivileged account and is never replaced by accident.
state = call("certificate")
shown = state["certificate"]
pem = (private / "tls/server.crt").read_text()
print_of = hashlib.sha256(ssl.PEM_cert_to_DER_cert(pem)).hexdigest().upper()
assert shown["fingerprint"].replace(":", "") == print_of and shown["address"] == ADDRESS and shown["valid"]
assert 89 * 86400 < shown["until"] - time.time() < 90 * 86400
for one in (private, private / "tls", private / "tls/server.key"):
    assert one.stat().st_uid == nobody.pw_uid and not one.stat().st_mode & 0o077, one
error("certificate", "exists")
error("recover", "missing")
assert call("status")["certificate"] == shown
choose(address="10.23.2.1", management="client", customer="own")
error("password", "certificate")  # Made for another address.
choose()
print("PASS setup page: clock, networks and address are checked first, one certificate for one address")

# The code exists once: in this answer.
window = call("password")
code = window["code"]
assert len(code) == 32 and window["address"] == ADDRESS and window["left"] == 300, window
state = call("status")
assert state["window"] == "open" and 290 < state["left"] <= 300 and not state["serving"] and code not in json.dumps(state)
pid = int((tmp / "window").read_text().split()[0])
listener = Path(f"/proc/{pid}")
assert os.readlink(listener / "exe") == str(tmp / "programs/httpsd") and code.encode() not in (listener / "cmdline").read_bytes()
assert f"Uid:\t{nobody.pw_uid}\t{nobody.pw_uid}\t{nobody.pw_uid}" in (listener / "status").read_text()
assert "Groups:\t \n" in (listener / "status").read_text() or "Groups:\t\n" in (listener / "status").read_text()
assert (listener / "environ").read_bytes() == b"PATH=/usr/sbin:/usr/bin:/sbin:/bin\0"
for fd in (listener / "fd").iterdir():
    assert str(tmp) not in os.readlink(fd), os.readlink(fd)  # No lock and no store in its hands.
assert not any(code in one.read_text() for one in tmp.iterdir() if one.is_file() and one.stat().st_size < 200)
for name in ("password", "certificate", "renew"):
    assert call(name)["error"] in ("open", "exists"), name
assert submit("0" * 32, "a wrong code changes nothing", "setup") == 403 and not call("status")["owner"]
assert submit(code, "first owner password", "setup") == 201
log = closed("done")
waits(lambda: len(calls.read_text().splitlines()) == 4, "restart")
assert calls.read_text().splitlines() == ["kahaf-https stop", "kahaf stop", "kahaf restart", "kahaf-https restart"]
state = call("status")
assert state["owner"] and state["left"] == 0 and state["window"] == "done"
verifier, store = (private / "state/admin.verifier").read_bytes(), (private / "state/billing.db").read_bytes()
error("password", "exists")
print("PASS setup page: one code for one password, listener without rights, services back afterwards")

# A reset that is cancelled, abandoned or refused keeps the old password.
calls.write_text("")
error("cancel", "closed")
old = call("recover")["code"]
assert old != code and call("status")["window"] == "open"
assert call("cancel")["window"] == "closed"
assert calls.read_text().splitlines()[-2:] == ["kahaf restart", "kahaf-https restart"]
current = call("recover")["code"]
for turn in range(5):
    assert submit(old, "guessing again and again", "recover") == (403 if turn < 4 else 410), turn
closed("closed")
assert (private / "state/admin.verifier").read_bytes() == verifier
# The helper that waits may die. The next window still has to be possible.
time.sleep(.5)
code = call("recover")["code"]
pid = int((tmp / "window").read_text().split()[0])
parent = int(Path(f"/proc/{pid}/stat").read_text().rsplit(")", 1)[1].split()[1])
os.kill(parent, signal.SIGKILL)
waits(lambda: call("status")["window"] != "open", "lock")
error("recover", "failed")  # The port is still taken.
os.kill(pid, signal.SIGTERM)
waits(lambda: not Path(f"/proc/{pid}").exists() or "Z" in Path(f"/proc/{pid}/stat").read_text(), "listener")
time.sleep(.5)
code = call("recover")["code"]
assert submit(code, "second owner password", "recover") == 201
closed("done")
assert (private / "state/admin.verifier").read_bytes() != verifier and (private / "state/billing.db").read_bytes() == store
print("PASS setup page: password reset, cancelled, guessed and interrupted windows")

# A new certificate restarts only the listener.
time.sleep(.5)
calls.write_text("")
renewed = call("renew")["certificate"]
assert renewed["fingerprint"] != shown["fingerprint"] and calls.read_text() == "kahaf-https restart\n"
choose(address="10.23.2.1", management="client", customer="own")
assert call("renew")["certificate"]["address"] == "10.23.2.1"
choose()
# While the panel runs, the status says so. Another program on the port does not count.
with socket.socket() as other:
    other.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    other.bind((ADDRESS, 8443))
    other.listen()
    assert not call("status")["serving"]
    call("renew")
    error("recover", "failed")
store_dir = private / "state"
panel = subprocess.Popen([tmp / "programs/httpsd", "own", "client", ADDRESS], user=nobody.pw_uid, group=nobody.pw_gid, extra_groups=[])
waits(lambda: call("status")["serving"], "serving")
# Nor does our own listener once its address has left. It holds still here,
# because it would notice by itself.
atexit.register(panel.kill)
panel.send_signal(signal.SIGSTOP)
sh("ip", "address", "del", ADDRESS + "/24", "dev", "own")
assert not call("status")["serving"]
sh("ip", "address", "add", ADDRESS + "/24", "dev", "client")
assert not call("status")["serving"]
sh("ip", "address", "del", ADDRESS + "/24", "dev", "client")
sh("ip", "address", "add", ADDRESS + "/24", "dev", "own")
assert call("status")["serving"]
panel.kill()
panel.wait()

# The way from outside: the owner's ZeroTier network, joined and nothing else.
FAR, NETWORK, KEY = "10.99.0.1", "0123456789abcdef", "a1b2c3d4e5:0:public:private"
error("join", "package")
assert "tunnel" in call("leave")  # Turning off works without the package.
(tmp / "services/zerotier").write_text(f"#!/bin/sh\necho zerotier \"$*\" >> {calls}\n")
(tmp / "services/zerotier").chmod(0o755)
fresh = f"config zerotier 'global'\n\toption enabled '0'\n\toption secret '{KEY}'\n"
earth = "config network 'earth'\n\toption id '8056c2e21c000001'\n"
zerotier = tmp / "root/config/zerotier"
zerotier.write_text(fresh + earth)
for change in ({}, {"remote": "1"}, {"remote_network": NETWORK}, {"remote": "1", "remote_network": NETWORK[1:]},
               {"remote": "1", "remote_network": NETWORK.upper()}):
    choose(**change)
    error("join", "network")
far = {"remote": "1", "remote_network": NETWORK}
choose(**far)
# Somebody else's network stays, whichever way it is written.
for other in ("config network\n\toption id '1111111111111111'\n", earth.replace("8056c2e21c000001", "2222222222222222")):
    zerotier.write_text(fresh + other)
    error("join", "other")
    assert zerotier.read_text() == fresh + other
zerotier.write_text(fresh + earth)
edits = tmp / "edits-0" / "zerotier"
edits.parent.mkdir()
edits.write_text("zerotier.global.port='1'\n")
error("join", "unsaved")
edits.unlink()
error("remote", "approval")
calls.write_text("")
state = call("join")
assert state["tunnel"] == {"installed": True, "joined": True, "node": KEY[:10], "address": ""} and "private" not in json.dumps(state)
assert calls.read_text().splitlines() == ["kahaf-tunnel start", "zerotier enable", "zerotier restart"]
assert (tmp / "tunnel/devicemap").read_text() == f"{NETWORK}=tunnel\n"
assert json.loads((tmp / "tunnel/local.conf").read_text()) == {
    "settings": {"portMappingEnabled": False, "interfacePrefixBlacklist": ["br-"]}}
assert "earth" not in zerotier.read_text() and option("zerotier.global.secret") == KEY
assert {one: option("zerotier.kahaf." + one) for one in ("id", "allow_managed", "allow_global", "allow_default", "allow_dns")} == {
    "id": NETWORK, "allow_managed": "1", "allow_global": "0", "allow_default": "0", "allow_dns": "0"}
assert option("zerotier.global.config_path") == str(tmp / "tunnel") and option("zerotier.global.copy_config_path") == "1"
assert call("join")["tunnel"]["joined"]  # Again changes nothing.
error("remote", "approval")

# The owner approves the router and it gets an address.
sh("ip", "link", "add", "tunnel", "type", "veth", "peer", "name", "owner")
sh("ip", "link", "set", "tunnel", "up")
sh("ip", "link", "set", "owner", "up")
sh("ip", "address", "add", "8.8.8.8/24", "dev", "tunnel")
error("remote", "approval")  # Never a public one.
sh("ip", "address", "add", FAR + "/24", "dev", "tunnel")
state = call("status")
assert state["tunnel"]["address"] == FAR and "tunnel" not in [one["device"] for one in state["addresses"]]
choose(**{**far, "customer": "gone"})
error("remote", "network")
assert not (private / "remote").exists()
choose(**far)
calls.write_text("")
first = call("status")["certificate"]
made = call("remote")
assert made["remote_certificate"]["address"] == FAR and made["remote_certificate"]["valid"] and made["certificate"] == first
assert option("kahaf.main.remote_address") == FAR
assert made["remote_certificate"]["fingerprint"] != first["fingerprint"] and calls.read_text() == "kahaf-https restart\n"
again = call("remote")
assert again["remote_certificate"]["fingerprint"] != made["remote_certificate"]["fingerprint"] and again["certificate"] == first
for one in (private / "remote", private / "remote/tls", private / "remote/tls/server.key"):
    assert one.stat().st_uid == nobody.pw_uid and not one.stat().st_mode & 0o077, one

command = [tmp / "programs/httpsd", "tunnel", "client", FAR, "remote"]
who = {"user": nobody.pw_uid, "group": nobody.pw_gid, "extra_groups": []}
second = subprocess.Popen(command, **who)
atexit.register(second.kill)
waits(lambda: call("status")["remote"], "remote")
# One listener does not pass for the other.
assert not call("status")["serving"]
panel = subprocess.Popen([tmp / "programs/httpsd", "own", "client", ADDRESS], **who)
atexit.register(panel.kill)
waits(lambda: call("status")["serving"], "both")


def fetch(path, encoding="", pause=0.0):
    """One file through the tunnel's listener, as slowly as a bad mobile link."""
    context = ssl.create_default_context(cadata=(private / "remote/tls/server.crt").read_text())
    with socket.socket() as raw:
        raw.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 2048)
        raw.settimeout(20)
        raw.connect((FAR, 8443))
        with context.wrap_socket(raw, server_hostname=FAR) as tls:
            tls.sendall(f"GET {path} HTTP/1.1\r\nHost: {FAR}:8443\r\n{encoding}\r\n".encode())
            answer = b""
            while part := tls.recv(8192):
                answer += part
                time.sleep(pause)
    head, body = answer.split(b"\r\n\r\n", 1)
    return head.decode().lower() + "\r\n", body


# The owner's phone got half of the script and a page that did nothing.
script = (tmp / "pkg/src/billing/app.js").read_bytes()
(tmp / "pkg/src/panel/app.js").write_bytes(script)
(tmp / "pkg/src/panel/app.js.gz").write_bytes((tmp / "pkg/src/billing/app.js.gz").read_bytes())
Path("/proc/sys/net/ipv4/tcp_wmem").write_text("4096 16384 32768")  # Of this namespace. A real link holds less than veth.
began = time.monotonic()
head, body = fetch("/app.js", pause=.45)
assert body == script, f"{len(body)} of {len(script)}"
assert f"content-length: {len(script)}\r\n" in head and "content-encoding" not in head
assert time.monotonic() - began > 14, "not slow enough to show anything"
for encoding in ("Accept-Encoding: gzip, deflate, br\r\n", "Accept-Encoding: br,GZIP\r\n"):
    head, body = fetch("/app.js", encoding)
    assert "content-encoding: gzip\r\n" in head and f"content-length: {len(body)}\r\n" in head
    assert gzip.decompress(body) == script and len(body) * 3 < len(script)
for encoding in ("Accept-Encoding: br\r\n", "Accept-Encoding: gzip;q=0\r\n", "Accept-Encoding: xgzip\r\n"):
    head, body = fetch("/app.js", encoding)
    assert body == script and "content-encoding" not in head
print("PASS setup page: a slow link gets the whole script, packed where the browser takes it")
second.kill()
second.wait()
state = call("status")
assert state["serving"] and not state["remote"]
# The tunnel may come later or go for a while. The listener waits for it.
sh("ip", "link", "del", "tunnel")
second = subprocess.Popen(command, **who)
atexit.register(second.kill)
time.sleep(1)
assert second.poll() is None and not call("status")["remote"] and call("status")["serving"]
sh("ip", "link", "add", "tunnel", "type", "veth", "peer", "name", "owner")
sh("ip", "address", "add", FAR + "/24", "dev", "tunnel")
sh("ip", "link", "set", "owner", "up")
sh("ip", "link", "set", "tunnel", "up")
waits(lambda: call("status")["remote"], "tunnel is back")
for one in (second, panel):
    one.kill()
    one.wait()
# A certificate for another address does not start it.
sh("ip", "address", "add", "10.99.0.3/24", "dev", "tunnel")
wrong = subprocess.run([*command[:3], "10.99.0.3", "remote"], **who, capture_output=True, text=True, timeout=10)
assert wrong.returncode == 1, wrong
# The saved address stays while the router has it.
assert call("status")["tunnel"]["address"] == FAR
sh("ip", "address", "del", FAR + "/24", "dev", "tunnel")
calls.write_text("")
state = call("leave")
assert not state["tunnel"]["joined"] and calls.read_text().splitlines() == ["kahaf-https restart", "zerotier stop"]
assert option("kahaf.main.remote") == "0" and option("kahaf.main.remote_network") == NETWORK
assert option("zerotier.global.enabled") == "0" and option("zerotier.kahaf.id") == "" and option("zerotier.global.secret") == KEY
sh("ip", "link", "del", "tunnel")
choose()
print("PASS setup page: the tunnel has its own certificate and listener, and the first panel does not depend on it")
# Two owners at once: one window.
answers = []
crowd = [threading.Thread(target=lambda: answers.append(call("recover"))) for _ in range(4)]
for one in crowd:
    one.start()
for one in crowd:
    one.join()
assert sorted(sorted(one) for one in answers).count(["error"]) == 3, answers
call("cancel")
# A private folder that is not ours is refused.
os.chown(private, 0, 0)
assert call("renew") == {"error": "failed"} and "certificate" in call("status")
assert "unexpected" not in calls.read_text()


# What a restored OpenWrt backup leaves behind: files as they were, folders of root.
def repair(code=0):
    r = subprocess.run([helper, "repair"], capture_output=True, text=True, timeout=10)
    assert r.returncode == code and not r.stderr, r
    return r.stdout


def private_now():
    return all(one.stat().st_uid == nobody.pw_uid and not one.stat().st_mode & 0o077 for one in (private, *private.rglob("*")))


files = {one: one.read_bytes() for one in private.rglob("*") if one.is_file()}
worker = [tmp / "programs/admin", "service", store_dir, tmp / "run"]
(tmp / "run").mkdir(mode=0o700)
os.chown(tmp / "run", nobody.pw_uid, nobody.pw_gid)
who = {"user": nobody.pw_uid, "group": nobody.pw_gid, "extra_groups": []}
listen = [tmp / "programs/httpsd", "own", "client", ADDRESS]
for mode in (0o755, 0o700):
    for one in (private, private / "state", private / "tls", private / "remote", private / "remote/tls"):
        os.chown(one, 0, 0)
        one.chmod(mode)
    # Both programs end at once, as on the router.
    assert subprocess.run(worker, **who, timeout=10).returncode != 0
    if mode == 0o700:
        assert subprocess.run(listen, **who, timeout=10).returncode != 0
    assert "5 entries" in repair() and private_now() and repair() == ""
    running = [subprocess.Popen(one, **who) for one in (worker, listen)]
    waits(lambda: call("status")["serving"] and (tmp / "run/control.sock").exists(), "started")
    for one in running:
        assert one.poll() is None
        one.terminate()
        one.wait()
# Another account number, open modes. Names that lead outside are left alone.
outside = tmp / "outside"
outside.write_text("not ours")
outside.chmod(0o644)
os.symlink(outside, private / "state/link")
os.link(outside, private / "state/second")
for one in files:
    os.chown(one, 4242, 4242)
    one.chmod(0o644)
assert f"{len(files)} entries" in repair()
assert outside.stat().st_uid == 0 and outside.stat().st_mode & 0o777 == 0o644 and outside.read_text() == "not ours"
(private / "state/link").unlink()
(private / "state/second").unlink()
assert private_now() and files == {one: one.read_bytes() for one in files}
moved = private.rename(tmp / "moved")
assert repair() == "" and not private.exists()
private.symlink_to(moved)
os.chown(moved, 0, 0)
repair(1)
assert moved.stat().st_uid == 0
assert subprocess.run([helper, "repair"], capture_output=True, timeout=10, **who).returncode != 0
print("PASS setup page: a restored private folder is taken over, links are not followed")
print("PASS setup page: renewal, a taken port, parallel requests and a foreign folder")
