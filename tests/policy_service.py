"""Access enforcement against real nftables and forwarded packets.

Runs as root in an empty network namespace that acts as the router. Customers,
a personal device and the server are peers in their own namespaces. The rows
are synthetic. The program under test uses a simulated clock and a shorter
table check, nothing else.
"""
import datetime
import os
from pathlib import Path
import re
import signal
import socket
import sqlite3
import subprocess
import sys
import time

build = Path(sys.argv[1])
if socket.if_nameindex() != [(1, "lo")] or os.readlink("/proc/self/ns/net") == sys.argv[2]:
    raise RuntimeError("Expected an empty disposable network namespace")
UID = GID = 41873  # an unprivileged number that owns only the lab files
state, runtime, clock = build / "state", build / "runtime", build / "clock"
SERVER, GATEWAY = "192.0.2.2", "10.66.0.1"
IPV6 = Path("/proc/net/if_inet6").exists()
SERVER6 = "fd99::2"
OFF, ACTIVE, CLOCK, OFFLOAD, STORAGE, RULES = range(6)
TABLE = "netdev kahaf_policy"
children = []

# Every connection carries numbered lines both ways without waiting.
STREAM = """
import socket, sys, threading, time
def carry(s, seen):
    def push():
        try:
            while True: s.sendall(b"x\\n"); time.sleep(.05)
        except OSError: pass
    threading.Thread(target=push, daemon=True).start()
    n = 0
    while True:
        try: data = s.recv(4096)
        except OSError: return
        if not data: return
        n += len(data)
        with open(seen, "w") as f: f.write(str(n))
"""
SERVE = STREAM + """
def udp(family, host):
    u = socket.socket(family, socket.SOCK_DGRAM)
    if family == socket.AF_INET6: u.setsockopt(socket.IPPROTO_IPV6, socket.IPV6_V6ONLY, 1)
    u.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1)
    u.bind((host, 7000))
    while True:
        data, peer = u.recvfrom(4096)
        u.sendto(data, peer)
def tcp(family, host):
    l = socket.create_server((host, 7001), family=family)
    while True:
        s, peer = l.accept()
        threading.Thread(target=carry, args=(s, sys.argv[1] + peer[0].replace(":", "_")), daemon=True).start()
families = [(socket.AF_INET, "0.0.0.0")] + ([(socket.AF_INET6, "::")] if sys.argv[2] == "6" else [])
for f in families:
    for work in (udp, tcp): threading.Thread(target=work, args=f, daemon=True).start()
time.sleep(.3)
print("ready", flush=True)
threading.Event().wait()
"""
CALL = STREAM + """
s = socket.create_connection((sys.argv[1], 7001), timeout=5)
s.settimeout(None)
print("ready", flush=True)
carry(s, sys.argv[2])
"""
BULK = """
import os, socket, sys, time
host, port, role, go = sys.argv[1], int(sys.argv[2]), sys.argv[3], sys.argv[4:]
if host: s = socket.create_connection((host, port), timeout=10)
else:
    l = socket.create_server(("0.0.0.0", port))
    print("ready", flush=True)
    s = l.accept()[0]
s.settimeout(10)
if host: print("ready", flush=True)
begin = time.monotonic()
if role == "send":
    try:
        while True: s.sendall(bytes(65536))
    except OSError: pass
else:
    # Streams that compete are measured from the same moment on.
    while go and not os.path.exists(go[0]): s.recv(65536)
    if go: begin = os.stat(go[0]).st_mtime - time.time() + time.monotonic()
    # The first second may run at twice the limit. Measure after that.
    while time.monotonic() < begin + 2: s.recv(65536)
    n, begin = 0, time.monotonic()
    while time.monotonic() < begin + 3: n += len(s.recv(8192))
    print(n / (time.monotonic() - begin), flush=True)
"""
PROBE = """
import socket, sys
host, tries = sys.argv[1], int(sys.argv[2])
s = socket.socket(socket.AF_INET6 if ":" in host else socket.AF_INET, socket.SOCK_DGRAM)
s.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1)
s.settimeout(.4)
for _ in range(tries):
    s.sendto(b"probe", (host, 7000))
    try: s.recv(64); sys.exit(0)
    except socket.timeout: pass
sys.exit(3)
"""


WEB = """
import socket, sys
l = socket.create_server((sys.argv[1], int(sys.argv[2])))
print("ready", flush=True)
while True:
    s, peer = l.accept()
    s.settimeout(5)
    # The portal marks its answer like this, see enforce/gate.h.
    s.setsockopt(socket.IPPROTO_IP, socket.IP_TOS, int(s.recv(4096).split(b" ")[1][1:] or 0) << 2)
    s.sendall((sys.argv[3] + " " + peer[0]).encode())
    s.close()
"""
VISIT = """
import socket, sys
try: s = socket.create_connection((sys.argv[1], int(sys.argv[2])), timeout=2)
except socket.timeout: sys.exit(3)
except ConnectionRefusedError: sys.exit(4)
s.sendall(b"GET /%s HTTP/1.1\\r\\n\\r\\n" % sys.argv[3].encode())
print(s.recv(100).decode(), s.getpeername()[0])
"""

# A name server that repeats the question behind its number, with its own name.
NAMES = """
import socket, sys
s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
s.bind((sys.argv[1], 53))
print("ready", flush=True)
while True:
    data, peer = s.recvfrom(4096)
    s.sendto(data[:2] + sys.argv[2].encode() + b" " + data[2:], peer)
"""
# Old routers ask several servers from one fixed port. All go out before the first answer is read.
QUESTION = """
import socket, sys
s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
s.bind(("0.0.0.0", 1024))
s.settimeout(1)
for i, host in enumerate(sys.argv[1:]): s.sendto(bytes([7, i]) + host.encode(), (host, 53))
answers = {}
try:
    while len(answers) < len(sys.argv) - 1:
        data, peer = s.recvfrom(4096)
        answers[data[1]] = (peer[0], peer[1], data[0], data[2:].decode())
except socket.timeout: pass
for i, host in enumerate(sys.argv[1:]):
    if i in answers: assert answers[i][:3] == (host, 53, 7), answers
print("|".join(answers[i][3] if i in answers else "" for i in range(len(sys.argv) - 1)))
"""


# The name server of the router: one known name, whose addresses are in a file.
RESOLVER = """
import socket, sys
s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
s.bind(("127.0.0.1", 53))
print("ready", flush=True)
while True:
    data, peer = s.recvfrom(512)
    found = [] if b"\\3app\\4bank\\7example\\0" not in data else open(sys.argv[1]).read().split()
    s.sendto(data[:2] + bytes([129, 128 if found else 131]) + data[4:6] + bytes([0, len(found), 0, 0, 0, 0]) + data[12:] + b"".join(
        b"\\xc0\\x0c\\0\\1\\0\\1\\0\\0\\0\\x09\\0\\4" + socket.inet_aton(a) for a in found), peer)
"""


def inside(ns):
    return ["nsenter", "-t", str(ns.pid), "-n"] if ns else []


def ip(*args, ns=None):
    subprocess.run([*inside(ns), "ip", *args], check=True, timeout=10)


def nft(text):
    subprocess.run(["nft", "-f", "-"], input=text.encode(), check=True, timeout=10)


def listing(table=TABLE):
    out = subprocess.run(["nft", "-a", "list", "table", *table.split()], capture_output=True, timeout=10)
    return out.stdout.decode() if not out.returncode else ""


def ready(p):
    children.append(p)
    assert p.stdout.readline() == b"ready\n"
    return p


def peer(name, address, gateway, mac=None, six=None):
    ns = ready(subprocess.Popen(["unshare", "--net", "sh", "-c", "echo ready; exec sleep 900"], stdout=subprocess.PIPE))
    ip("link", "add", name, "type", "veth", "peer", "name", "eth0", "netns", str(ns.pid))
    if mac:
        ip("link", "set", "eth0", "address", mac, ns=ns)
    ip("addr", "add", address, "dev", "eth0", ns=ns)
    ip("link", "set", "eth0", "up", ns=ns)
    ip("link", "set", name, "up")
    ip("route", "add", "default", "via", gateway, ns=ns)
    if IPV6 and six:
        ip("addr", "add", six[0], "dev", "eth0", "nodad", ns=ns)
        ip("-6", "route", "add", "default", "via", six[1], ns=ns)
    return ns


def serve(ns, tag):
    return ready(subprocess.Popen([*inside(ns), sys.executable, "-c", SERVE, build / f"seen-{tag}-",
                                   "6" if IPV6 else "4"], stdout=subprocess.PIPE))


def web(ns, address, port, name):
    return ready(subprocess.Popen([*inside(ns), sys.executable, "-c", WEB, address, str(port), name], stdout=subprocess.PIPE))


def visit(ns, host, port=80, sign=""):
    """Who answers a web request, or None when it gets no answer."""
    p = subprocess.run([*inside(ns), sys.executable, "-c", VISIT, host, str(port), str(sign)], capture_output=True, timeout=20)
    assert p.returncode in (0, 3, 4), p.stderr
    return {3: None, 4: "refused"}[p.returncode] if p.returncode else p.stdout.decode().strip()


def names_from(ns, *hosts):
    """Who answers the question for each of these name servers. Every answer seems to come from the one asked."""
    p = subprocess.run([*inside(ns), sys.executable, "-c", QUESTION, *hosts], capture_output=True, timeout=20)
    assert not p.returncode, p.stderr
    return p.stdout.decode().rstrip("\n").split("|")


def reaches(ns, host, tries=3):
    code = subprocess.run([*inside(ns), sys.executable, "-c", PROBE, host, str(tries)], timeout=20).returncode
    assert code in (0, 3), code  # Any local error is a broken test, never a denial.
    return code == 0


class Flow:
    """One established connection with traffic in both directions."""
    def __init__(self, ns, host, source):
        self.ends = [build / f"flow-{host}-{source}".replace(":", "_"),
                     build / ("seen-wan-" + source.replace(":", "_"))]
        self.process = ready(subprocess.Popen([*inside(ns), sys.executable, "-c", CALL, host, self.ends[0]],
                                              stdout=subprocess.PIPE))

    def counts(self):
        return [int(p.read_text() or 0) if p.exists() else 0 for p in self.ends]

    def moves(self, limit):
        """Both ends receive new data within the limit, on the same connection."""
        first, end = self.counts(), time.monotonic() + limit
        while not all(b > a for a, b in zip(first, self.counts())):
            assert self.process.poll() is None
            if time.monotonic() > end:
                return False
            time.sleep(.05)
        return True

    def resumes(self):
        """A TCP sender doubles its wait after every loss. After a silence of n
        seconds the next packet can be n seconds away, whatever the rules say."""
        heard = max(p.stat().st_mtime for p in self.ends if p.exists())
        return self.moves(time.time() - heard + 10)

    def silent(self, limit):
        """Neither end receives anything for a second, soon after the change."""
        end = time.monotonic() + limit
        while True:
            first = self.counts()
            time.sleep(1)
            if first == self.counts():
                return self.process.poll() is None
            if time.monotonic() > end:
                return False


def day(offset=0):
    now = datetime.datetime.now(datetime.timezone(datetime.timedelta(hours=6))) + datetime.timedelta(days=offset)
    return int(now.strftime("%Y%m%d"))


def edit(*args, when=0):
    subprocess.run([build / "edit", state / "billing.db", str(day(when)), *map(str, args)], check=True, timeout=10,
                   user=UID, group=GID, extra_groups=[], umask=0o077)


def set_clock(offset=0, synced=1):
    temp = build / "clock.new"
    temp.write_text(f"{offset} {synced}\n")
    temp.replace(clock)


def mode():
    """mode, installed, allowed, denied, day"""
    try:
        data = (runtime / "policy.state").read_bytes()
    except FileNotFoundError:
        return (OFF, 0, 0, 0, 0)
    assert len(data) == 40
    return tuple(int.from_bytes(data[i:i + 4], sys.byteorder) for i in range(16, 36, 4))


def sharing():
    """Off, on, failed, foreign or no internet line"""
    data = (runtime / "policy.state").read_bytes() if (runtime / "policy.state").exists() else bytes(40)
    return int.from_bytes(data[36:40], sys.byteorder)


def queues():
    """Interfaces with one of our queues"""
    out = subprocess.check_output(["tc", "qdisc", "show"], timeout=10).decode()
    return sorted(re.findall(r"^qdisc htb 4b41: dev (\S+) root", out, re.M))


def until(check, what, seconds=8):
    limit = time.monotonic() + seconds
    while not check():
        assert process is None or process.poll() is None, (what, process.returncode)
        assert time.monotonic() < limit, (what, mode(), listing())
        time.sleep(.05)


def start(program="policy", *notice):
    (runtime / "policy.state").unlink(missing_ok=True)
    p = subprocess.Popen([build / program, "br-customer", state, runtime, *notice],
                         env={"ASAN_OPTIONS": "detect_leaks=0", "TZ": "UTC"})
    children.append(p)
    return p


def child(pid):
    return int(Path(f"/proc/{pid}/task/{pid}/children").read_text())


def status(pid):
    return dict(line.split(":\t", 1) for line in Path(f"/proc/{pid}/status").read_text().splitlines() if ":\t" in line)


def running(pid):
    try:
        return "Z" not in status(pid)["State"]
    except (FileNotFoundError, ProcessLookupError):  # It can end between open and read.
        return False


def bridge():
    ip("link", "add", "br-customer", "type", "bridge")
    for name in people:
        ip("link", "set", "c-" + name, "master", "br-customer")
    ip("addr", "add", GATEWAY + "/24", "dev", "br-customer")
    if IPV6:
        ip("addr", "add", "fd66::1/64", "dev", "br-customer", "nodad")
    ip("link", "set", "br-customer", "up")


def access(*allowed):
    """Exactly these customers reach the server. Everybody reaches the router."""
    for name, ns in people.items():
        for host in (SERVER, SERVER6) if IPV6 else (SERVER,):
            assert reaches(ns, host, 3 if name in allowed else 2) == (name in allowed), (name, host, mode(), listing())
        assert reaches(ns, GATEWAY) and reaches(ns, "10.66.0.255"), name
        assert not IPV6 or reaches(ns, "fd66::1"), name
    assert reaches(home, SERVER) and reaches(home, "10.77.0.1") and reaches(None, SERVER)
    # The server can open a path to the personal network as before.
    assert reaches(server, "10.77.0.2")


def join(name, silent=True):
    """A phone that joins the Wi-Fi asks everybody for an address."""
    if silent:
        until(lambda: MAC[name] not in held("seen"), "silence of " + name, 20)
    raw = ("import socket\ns=socket.socket(socket.AF_INET,socket.SOCK_DGRAM)\ns.setsockopt(1,socket.SO_BROADCAST,1)\n"
           "s.bind(('0.0.0.0',68))\ns.sendto(bytes(300),('255.255.255.255',67))\n")
    subprocess.run([*inside(people[name]), sys.executable, "-c", raw], check=True, timeout=10)


def held(name):
    """The contents of one changing set."""
    return re.search(r"set %s \{.*?\n\t\}" % name, listing(), re.S)[0]


def reminder():
    """In the grace period the connection check finds the notice, once per connection. Nothing else changes."""
    site, page = "site 10.66.0.12 %s", "notice 10.66.0.12 %s"
    other, third, missing, grace = "192.0.2.3", "192.0.2.4", "198.51.100.7", people["grace"]
    for address in (other, third):
        ip("addr", "add", address + "/24", "dev", "eth0", ns=server)
    portal = web(None, "10.66.0.3", 8080, "notice")
    table = [line for line in listing().splitlines() if "handle" in line]
    flow = Flow(grace, SERVER, "10.66.0.12")
    assert flow.moves(5) and visit(grace, SERVER) == site % SERVER
    until(lambda: MAC["grace"] not in held("fresh"), "a device that was there before", 12)
    join("grace", silent=False)  # A short loss of signal, the connections go on.
    assert visit(grace, SERVER) == site % SERVER and MAC["grace"] not in held("remind")
    flow.process.kill()
    flow.process.wait(timeout=5)
    flow = Flow(people["paid"], SERVER, "10.66.0.11")
    join("paid")
    assert visit(people["paid"], SERVER) == f"site 10.66.0.11 {SERVER}" and \
        not any(MAC["paid"] in held(name) for name in ("grace", "seen", "fresh", "remind"))
    # Joined. The check finds the page, also on a second look. Everything else works.
    join("grace")
    assert visit(grace, SERVER) == page % SERVER and visit(grace, missing) == page % missing
    assert visit(grace, SERVER, 8080) == f"other 10.66.0.12 {SERVER}" and reaches(grace, SERVER)
    assert not IPV6 or reaches(grace, SERVER6)
    # Something else than a check: this address opens directly, others do not yet.
    assert visit(grace, SERVER, sign=3) == page % SERVER
    assert visit(grace, SERVER) == site % SERVER and visit(grace, other) == page % other
    # An open page holds the reminder longer than the limit for a phone that never looks.
    assert visit(grace, missing, sign=2) == page % missing
    time.sleep(9)
    assert visit(grace, other) == page % other and flow.moves(2)
    # Closed. The next check succeeds, and a short loss of signal opens nothing again.
    assert visit(grace, "10.66.0.3", 8080, sign=1) == "notice 10.66.0.12 10.66.0.3"
    assert visit(grace, other) == site % other
    until(lambda: visit(grace, other) == site % other and MAC["grace"] not in held("fresh"), "a phone that was there before", 9)
    join("grace", silent=False)
    assert visit(grace, other) == site % other
    # A closed or open sign alone starts nothing.
    assert visit(grace, "10.66.0.3", 8080, sign=2) and visit(grace, other) == site % other
    # The next connection is reminded again. Nobody looks: it ends by itself.
    join("grace")
    assert visit(grace, other) == page % other
    until(lambda: MAC["grace"] not in held("remind"), "time limit", 9)
    assert visit(grace, other) == site % other
    # A portal that does not run: one refused request, then the real answer.
    portal.kill()
    portal.wait(timeout=5)
    join("grace")
    assert visit(grace, other) == "refused" and visit(grace, other) == site % other
    # Behind the router of a customer the packets have one hop less, and nobody joins here.
    subprocess.run([*inside(grace), "sh", "-c", "echo 63 >/proc/sys/net/ipv4/ip_default_ttl"], check=True, timeout=5)
    until(lambda: MAC["grace"] not in held("seen"), "silence", 9)
    assert visit(grace, other) == "refused" and visit(grace, other) == visit(grace, other) == site % other
    portal = web(None, "10.66.0.3", 8080, "notice")
    until(lambda: MAC["grace"] not in held("waiting"), "a portal that runs again", 12)
    for _ in range(3):  # Each connection, for as long as the grace period lasts.
        got = visit(grace, missing)
        assert got == page % missing and MAC["grace"] not in held("remind"), (got, listing())
        time.sleep(3)
    # Something else than a check: this address opens directly, the others stay as they are.
    assert visit(grace, third, sign=3) == page % third
    assert visit(grace, third) == site % third and visit(grace, missing) == page % missing
    assert visit(grace, SERVER, 8080) == f"other 10.66.0.12 {SERVER}" and reaches(grace, SERVER)
    # A portal that hangs costs a moment, not the internet.
    portal.send_signal(signal.SIGSTOP)
    ask = subprocess.Popen([*inside(grace), sys.executable, "-c", VISIT, other, "80", ""], stdout=subprocess.PIPE)
    time.sleep(2.5)
    assert visit(grace, other) == site % other
    portal.send_signal(signal.SIGCONT)
    ask.communicate(timeout=20)
    subprocess.run([*inside(grace), "sh", "-c", "echo 64 >/proc/sys/net/ipv4/ip_default_ttl"], check=True, timeout=5)
    portal.kill()
    portal.wait(timeout=5)
    time.sleep(2.5)  # One full comparison of the table.
    assert [line for line in listing().splitlines() if "handle" in line] == table and flow.moves(2), listing()
    flow.process.kill()
    flow.process.wait(timeout=5)
    print("PASS reminder in the grace period: each new connection, checks only, held, closed, time limit, no portal")
    print("PASS behind another router: every connection, other addresses directly, refused or hanging portal is left alone")


def keep_open(on, pace=512, hosts="app.bank.example"):
    """The settings file as the panel saves it, see policy/payqr.c."""
    data = b"KQR\1" + bytes([0, on]) + pace.to_bytes(2, "big") + bytes(1 + 120 + 1177) + hosts.encode().ljust(300, b"\0")
    temp = state / "payqr.new"
    temp.write_bytes(data)
    temp.chmod(0o600)
    os.chown(temp, UID, GID)
    temp.replace(state / "payqr")


def after_expiry():
    """A device whose plan has ended reaches only what the owner keeps open."""
    shop, moved, late = "192.0.2.3", "192.0.2.4", people["expired"]
    portal = web(None, "10.66.0.3", 8080, "notice")
    answers = build / "answers"
    answers.write_text(f"10.66.0.1 {shop}")  # The first one is private and must never open.
    ready(subprocess.Popen([sys.executable, "-c", RESOLVER, answers], stdout=subprocess.PIPE))
    edit("expire", OWNER["expired"], 1)
    until(lambda: mode()[2:4] == (3, 2), "expired")
    assert visit(late, shop, 8080) is None and visit(late, shop) == f"notice 10.66.0.13 {shop}" and "open4" not in listing()
    keep_open(1)
    until(lambda: re.search(r"elements = \{ 192.0.2.3 \}", held("open4") if "set open4" in listing() else ""), "open address", 12)
    assert mode()[2:4] == (3, 2) and MAC["expired"] in held("late") and MAC["expired"] not in held("allowed")
    assert visit(late, shop, 8080) == f"other 10.66.0.13 {shop}"
    assert visit(late, shop) == f"notice 10.66.0.13 {shop}"  # The check still finds the page.
    assert visit(late, SERVER, 8080) is None and not reaches(late, shop, 2) and not reaches(late, SERVER, 1)
    for name in ("blocked", "stranger"):
        assert visit(people[name], shop, 8080) is None, name
    assert visit(people["paid"], SERVER, 8080) == f"other 10.66.0.11 {SERVER}"
    # Slow, both ways.
    for up in (False, True):
        port, ends = str(7390 + up), []
        for where, host, role in ((server, "", "send recv"), (late, shop, "recv send")):
            ends.append(ready(subprocess.Popen([*inside(where), sys.executable, "-c", BULK, host, port, role.split()[up]],
                                               stdout=subprocess.PIPE)))
        rate = float(ends[not up].communicate(timeout=40)[0]) * 8 / 1e6
        ends[up].wait(timeout=30)
        assert rate < .8, rate
    # The name moves. Only the list changes, the rules stay.
    table = [line for line in listing().splitlines() if "handle" in line]
    answers.write_text(moved)
    until(lambda: moved in held("open4"), "another address", 30)
    assert shop in held("open4")  # A phone can still know the old one.
    assert visit(late, moved, 8080) == f"other 10.66.0.13 {moved}"
    time.sleep(2.5)  # One full comparison of the table.
    assert [line for line in listing().splitlines() if "handle" in line] == table
    nft(f"add element {TABLE} open4 {{ {SERVER} }}\n")  # Somebody else's change is repaired.
    until(lambda: SERVER not in held("open4"), "edited list")
    keep_open(0)
    until(lambda: "open4" not in listing(), "closed")
    assert visit(late, shop, 8080) is None and visit(late, shop) == f"notice 10.66.0.13 {shop}"
    (state / "payqr").unlink()
    edit("expire", OWNER["expired"], 0)
    until(lambda: mode()[2:4] == (4, 1), "after expiry")
    portal.kill()
    portal.wait(timeout=5)
    print("PASS after a plan has ended: only the open addresses, slowly, never for a block, moved names, repaired and closed")


process, people = None, {}
names = ["paid", "grace", "expired", "free", "blocked", "stranger"]
MAC = {name: f"02:ab:00:00:00:0{i}" for i, name in enumerate(names, 1)}
OWNER = {name: i for i, name in enumerate(names, 1)}
try:
    ip("link", "set", "lo", "up")
    for i, name in enumerate(names, 1):
        people[name] = peer("c-" + name, f"10.66.0.1{i}/24", GATEWAY, MAC[name], (f"fd66::1{i}/64", "fd66::1"))
    server = peer("wan", SERVER + "/24", "192.0.2.1", six=(SERVER6 + "/64", "fd99::1"))
    ip("addr", "add", "192.0.2.1/24", "dev", "wan")
    home = peer("personal", "10.77.0.2/24", "10.77.0.1")
    ip("addr", "add", "10.77.0.1/24", "dev", "personal")
    bridge()
    Path("/proc/sys/net/ipv4/ip_forward").write_text("1")
    if IPV6:
        ip("addr", "add", "fd99::1/64", "dev", "wan", "nodad")
        Path("/proc/sys/net/ipv6/conf/all/forwarding").write_text("1")
    # A stand-in for the router's own firewall, with its established shortcut.
    # No NAT here: the server tells the connections apart by address.
    firewall = """table inet fw4 {
        chain forward { type filter hook forward priority 0; policy accept; ct state established accept; }
    }
    """
    nft(firewall)
    protected = listing("inet fw4")
    serve(server, "wan")
    serve(None, "router")
    serve(home, "home")
    for path in (state, runtime):
        path.mkdir(mode=0o700)
        os.chown(path, UID, GID)
    set_clock()
    plans = dict(paid=(day(10), 5, 500), grace=(day(-1), 1, 500), expired=(day(-9), 5, 500),
                 free=(day(-9), 5, 0), blocked=(day(10), 5, 500))
    for name, plan in plans.items():
        edit("enroll", OWNER[name], *plan, when=-20)
        edit("attach", OWNER[name], OWNER[name] * 10, MAC[name].replace(":", "").upper(), when=-20)
    edit("block", OWNER["blocked"], 1, when=-3)
    access(*names)  # Baseline: without the service everybody is online.

    for args in (["lo", state, runtime], ["br-customer", "state", runtime], ["br-customer", build, runtime],
                 ["br-customer", state, runtime, GATEWAY], ["br-customer", state, runtime, GATEWAY, "80"],
                 ["br-customer", state, runtime, "portal", "8080"], ["br-customer", state, runtime, GATEWAY, "8080x"]):
        assert subprocess.run([build / "untouched", *args], capture_output=True, timeout=10).returncode == 1
    assert not listing()
    # The untouched build uses the kernel clock status of this machine.
    synced = subprocess.run([sys.executable, "-c", "import ctypes; b=ctypes.create_string_buffer(512); "
                             "raise SystemExit(ctypes.CDLL(None).adjtimex(b))"]).returncode not in (5, 255)
    process = start("untouched")
    until(lambda: mode()[:2] == (ACTIVE if synced else CLOCK, 1), "production clock check")
    process.terminate()
    assert process.wait(timeout=15) == 0 and not listing() and mode()[0] == OFF
    print("PASS production build: system clock", "synchronized" if synced else "not synchronized, reported")

    flows = [Flow(people["paid"], SERVER, "10.66.0.11"), Flow(people["blocked"], SERVER, "10.66.0.15")]
    if IPV6:
        flows += [Flow(people["paid"], SERVER6, "fd66::11"), Flow(people["blocked"], SERVER6, "fd66::15")]
    assert all(f.moves(5) for f in flows)
    process = start()
    until(lambda: mode() == (ACTIVE, 1, 3, 2, day()), "first decision")
    assert flows[1].silent(4) and flows[0].moves(2)
    access("paid", "grace", "free")
    print("PASS active, grace and free pass. Expired, blocked and unregistered do not. Router and personal paths work")

    rules = listing()
    chains = re.findall(r"hook (\w+) device \"([\w-]+)\" priority ([^;]+); policy (\w+);", rules)
    assert chains == [(h, "br-customer", "filter - 10", "accept") for h in ("ingress", "egress")], rules
    assert not re.search(r"\b(reject|queue|mark|[sd]nat|masquerade|redirect|dup|fwd|goto|jump|notrack)\b", rules)
    assert listing("inet fw4") == protected and rules.count(" drop") == 5
    parent, worker = status(process.pid), status(child(process.pid))
    assert parent["Uid"].split() == ["65534"] * 4 and parent["Groups"].strip() == ""
    assert all(int(parent[k], 16) == 1 << 12 for k in ("CapEff", "CapPrm", "CapInh", "CapBnd", "CapAmb"))
    assert worker["Uid"].split() == [str(UID)] * 4 and worker["Gid"].split() == [str(GID)] * 4
    assert all(not int(worker[k], 16) for k in ("CapEff", "CapPrm", "CapInh", "CapBnd", "CapAmb"))
    assert parent["NoNewPrivs"].strip() == worker["NoNewPrivs"].strip() == "1"
    second = subprocess.run([build / "policy", "br-customer", state, runtime], capture_output=True, timeout=15)
    assert second.returncode == 1 and b"already running" in second.stderr and listing() == rules
    print("PASS two unprivileged processes, one table and an unchanged firewall")

    # Frames that carry a VLAN tag belong to another interface, never to this one.
    # VLAN ID 0 only gives a priority. The kernel routes those, so the usual rules apply.
    nft('table netdev probe {\n chain c { type filter hook ingress device "br-customer" priority -5; policy accept;\n'
        + "".join("  ether type %s ether saddr %s counter\n" % (kind, MAC[name]) for name in ("stranger", "paid")
                  for kind in ("{ 8021q, 8021ad }", "ip")) + " }\n}\n")
    target = re.search(r"link/ether ([0-9a-f:]{17})", subprocess.check_output(
        ["ip", "link", "show", "br-customer"]).decode())[1].replace(":", "")
    for name in ("stranger", "paid"):
        raw = ("import socket\ns=socket.socket(socket.AF_PACKET,socket.SOCK_RAW)\ns.bind(('eth0',0))\n"
               "head=bytes.fromhex('%s%s')\n"
               "body=bytes.fromhex('0800450000200000400040110000')+bytes.fromhex('0a420010c0000202')+bytes(8)+bytes(30)\n"
               "for tag in ('','8100000a','81000000','8100e000','88a80000','8100000081000000','88a8000081000000'): "
               "s.send(head+bytes.fromhex(tag)+body)\n"
               % (target, MAC[name].replace(":", "")))
        subprocess.run([*inside(people[name]), sys.executable, "-c", raw], check=True, timeout=10)
    time.sleep(.3)
    counted = [int(n) for n in re.findall(r"counter packets (\d+)", listing("netdev probe"))]
    nft("delete table netdev probe\n")
    # The live connections of the paid customer add packets without a tag.
    assert counted[:3] == [1, 0, 4] and counted[3] >= 1, counted
    print("PASS priority tags neither open nor cut access, a second tag inside is refused, other VLANs pass")

    # A block, a payment and an expiry act on the connections that exist.
    def cut(change, source=0, limit=4):
        change()
        begin = time.monotonic()
        for f in flows[source::2]:
            assert f.silent(limit), (f.counts(), listing())
        return time.monotonic() - begin

    def back(change, source=0):
        change()
        # New connections show how fast the service acts.
        until(lambda: reaches(people["blocked" if source else "paid"], SERVER, 1), "access returns")
        for f in flows[source::2]:
            assert f.resumes(), (f.counts(), listing())
    cut(lambda: edit("block", 1, 1))
    access("grace", "free")
    back(lambda: edit("block", 1, 0))
    cut(lambda: edit("expire", 1, 1))
    back(lambda: edit("pay", 1, 500))
    back(lambda: edit("block", 5, 0), 1)
    access("paid", "grace", "free", "blocked")
    edit("pay", OWNER["expired"], 500)
    until(lambda: mode()[2:4] == (5, 0), "payment")
    access("paid", "grace", "expired", "free", "blocked")
    edit("attach", 1, 60, MAC["stranger"].replace(":", "").upper())
    until(lambda: mode()[2] == 6, "new device")
    access(*names)
    edit("detach", 1, 60)
    edit("block", 5, 1)
    until(lambda: mode()[2:4] == (4, 1), "removal")
    assert flows[1].silent(3)
    access("paid", "grace", "expired", "free")
    print("PASS block, unblock, expiry, payment, new and removed device within seconds, connections cut both ways")

    # Speed limits. One customer's two devices share the bucket, others do not.
    ports = iter(range(7200, 7300))

    def speed(ns, up=False, *go):
        """Starts one TCP stream. The receiving end measures it."""
        port, ends = str(next(ports)), []
        for where, host, role in ((server, "", "send recv"), (ns, SERVER, "recv send")):
            ends.append(ready(subprocess.Popen([*inside(where), sys.executable, "-c", BULK, host, port,
                                                role.split()[up], *go], stdout=subprocess.PIPE)))
        return ends[not up], ends[up]

    def result(run):
        """Mbit/s of TCP payload"""
        out = run[0].communicate(timeout=30)[0]
        run[1].wait(timeout=10)
        return float(out) * 8 / 1e6
    free = result(speed(people["free"]))
    edit("rate", 1, 20, 8)
    until(lambda: '"d1"' in listing() and '"u1"' in listing(), "limits")
    down, up = result(speed(people["paid"])), result(speed(people["paid"], up=True))
    assert 12 < down < 21 and 4 < up < 8.5, (down, up)
    assert result(speed(people["free"])) > 60 and free > 60, free
    edit("attach", 1, 61, MAC["stranger"].replace(":", "").upper())
    until(lambda: mode()[2] == 5, "second device")
    shared = sum(map(result, [speed(people["paid"]), speed(people["stranger"])]))
    assert 12 < shared < 21, shared
    edit("detach", 1, 61)
    edit("rate", 1, 0, 0)
    until(lambda: mode()[2] == 4 and '"d1"' not in listing(), "limits removed")
    assert result(speed(people["paid"])) > 60
    print(f"PASS speed limits: 20 down gave {down:.1f}, 8 up gave {up:.1f}, two devices shared {shared:.1f} Mbit/s")

    # Dhaka midnight ends the last grace day. Four simulated seconds remain.
    now = time.time()
    set_clock(int(86400 - (now + 21600) % 86400) - 4)
    time.sleep(1.5)
    assert mode()[2:] == (4, 1, day()) and reaches(people["grace"], SERVER)
    until(lambda: mode()[2:] == (3, 2, day(1)), "midnight", 7)
    assert not reaches(people["grace"], SERVER)
    set_clock()
    until(lambda: mode()[2:] == (4, 1, day()), "clock back")
    print("PASS expiry at Dhaka midnight")

    # Kill both processes. The rules stay, and a restart takes them over.
    def kill():
        worker = child(process.pid)
        process.kill()
        process.wait(timeout=10)
        end = time.monotonic() + 10
        while running(worker):
            assert time.monotonic() < end
            time.sleep(.05)
    rules = listing()
    kill()
    assert listing() == rules
    access("paid", "grace", "expired", "free")
    edit("block", 1, 1)  # Decided while nobody was running.
    (state / "billing.db").rename(state / "held.db")
    process = start()  # The records are unreadable, so the old rules stay.
    until(lambda: mode()[:2] == (STORAGE, 0), "unreadable at start")
    assert listing() == rules and flows[0].moves(2)
    (state / "held.db").rename(state / "billing.db")
    until(lambda: mode()[:4] == (ACTIVE, 1, 3, 2), "takeover")
    assert flows[0].silent(3) and not reaches(people["stranger"], SERVER, 1)
    back(lambda: edit("block", 1, 0))
    os.kill(child(process.pid), signal.SIGKILL)
    assert process.wait(timeout=15) == 1 and listing()
    process = start()
    until(lambda: mode()[:4] == (ACTIVE, 1, 4, 1), "restart after a lost child")
    print("PASS killed processes leave the rules in place and a restart takes over")

    # A leftover that guards another interface is removed at the start.
    kill()
    nft("delete table %s\ntable %s {\n chain upload { type filter hook ingress device \"personal\" priority -10; "
        "meta protocol { ip, ip6 } drop\n }\n}\n" % (TABLE, TABLE))
    assert not reaches(home, SERVER, 1)
    (state / "billing.db").rename(state / "held.db")
    process = start()
    until(lambda: mode()[0] == STORAGE, "foreign leftover")
    assert not listing() and reaches(home, SERVER)
    (state / "held.db").rename(state / "billing.db")
    until(lambda: mode()[0] == ACTIVE, "after foreign leftover")
    print("PASS leftover rules never reach another interface")

    # Somebody removes or edits the table.
    for change in ("delete table " + TABLE, "flush ruleset", f"flush chain {TABLE} download",
                   "add element %s allowed { %s }" % (TABLE, MAC["stranger"]),
                   "delete element %s allowed { %s }" % (TABLE, MAC["paid"])):
        old = listing()
        nft(change + "\n")
        if "ruleset" in change:
            nft(firewall)
        assert listing() != old
        until(lambda: listing().count(" drop") == 5 and MAC["paid"] in listing() and MAC["stranger"] not in listing(),
              change)
        assert not reaches(people["stranger"], SERVER, 2) and reaches(people["paid"], SERVER)
    print("PASS removed, flushed and edited table is repaired")

    # The interface is recreated, and the router gets another address.
    ip("link", "del", "br-customer")
    until(lambda: mode()[:2] == (RULES, 0), "interface gone")
    bridge()
    until(lambda: mode()[:2] == (ACTIVE, 1), "interface back")
    ip("addr", "add", "10.66.0.2/24", "dev", "br-customer")
    until(lambda: "10.66.0.2" in listing(), "new address")
    assert reaches(people["stranger"], "10.66.0.2")
    access("paid", "grace", "expired", "free")
    nft("delete table inet fw4\n" + firewall)
    access("paid", "grace", "expired", "free")
    print("PASS recreated interface, new router address and firewall reload")

    # A restore renames another file into place. Broken files change nothing.
    def swap(source):
        source.chmod(0o600)
        os.chown(source, UID, GID)
        os.replace(source, state / "billing.db")
    good = (state / "billing.db").read_bytes()
    edit("block", 1, 1)
    until(lambda: mode()[2:4] == (3, 2), "before restore")
    copy = state / "copy"
    copy.write_bytes(good)
    swap(copy)
    until(lambda: mode()[2:4] == (4, 1), "restore")
    assert reaches(people["paid"], SERVER)
    copy.write_bytes(b"not a database")
    swap(copy)
    until(lambda: mode()[:2] == (STORAGE, 1), "broken file", 20)
    nft("delete table %s\n" % TABLE)  # Repaired from memory.
    until(lambda: MAC["paid"] in listing(), "repair without records")
    access("paid", "grace", "expired", "free")
    copy.write_bytes(good)
    swap(copy)
    until(lambda: mode()[:2] == (ACTIVE, 1), "records back")
    db = sqlite3.connect(state / "billing.db", isolation_level=None)
    db.execute("BEGIN EXCLUSIVE")
    time.sleep(3)
    assert flows[0].resumes() and process.poll() is None
    db.execute("ROLLBACK")
    db.close()
    until(lambda: mode()[:4] == (ACTIVE, 1, 4, 1), "lock released")
    print("PASS restored, broken and locked records")

    # A reboot: no time, no rules, and a clock in 1970 or far ahead.
    process.terminate()
    assert process.wait(timeout=15) == 0 and not listing() and not (runtime / "policy.state").exists()
    access(*names)
    for offset in (-int(time.time()) + 100, 86400 * 400):
        set_clock(offset, 0)
        process = start()
        until(lambda: mode() == (CLOCK, 1, 4, 1, day()), "unset clock")
        access("paid", "grace", "expired", "free")
        process.terminate()
        assert process.wait(timeout=15) == 0
    process = start()
    until(lambda: mode()[0] == CLOCK, "unset clock again")
    edit("block", 1, 1)
    until(lambda: mode()[2:4] == (3, 2), "block without time")
    assert not reaches(people["paid"], SERVER, 2)
    edit("block", 1, 0)
    set_clock()
    until(lambda: mode()[:4] == (ACTIVE, 1, 4, 1), "clock set")
    print("PASS clean stop opens everything. Without a clock paid plans stay open and blocks apply")

    # Together with the collector, in both start orders.
    def used():
        try:
            db = sqlite3.connect((state / "usage.db").as_uri() + "?mode=ro", uri=True, timeout=5)
            try:
                return dict(db.execute("SELECT device,sum(up+down) FROM usage_daily WHERE device>0 GROUP BY device"))
            finally:
                db.close()
        except sqlite3.OperationalError:
            return {}

    def collect():
        p = subprocess.Popen([build / "traffic", "br-customer", state, runtime], env={"TZ": "UTC"})
        children.append(p)
        until(lambda: "down" in listing("netdev kahaf_usage"), "collector")
        return p
    for flow in flows:
        flow.process.kill()
        flow.process.wait(timeout=5)
    time.sleep(1)
    meter = collect()
    for order in range(2):
        time.sleep(5)
        before = used()
        for _ in range(5):
            assert reaches(people["paid"], SERVER) and not reaches(people["blocked"], SERVER, 1)
        until(lambda: used().get(10, 0) >= before.get(10, 0) + 5 * 2 * 33, "counted", 20)
        time.sleep(5)
        assert used().get(50, 0) == before.get(50, 0), "blocked packets were counted"
        if not order:
            process.terminate()
            assert process.wait(timeout=15) == 0 and listing("netdev kahaf_usage") and not listing()
            process = start()
            until(lambda: mode()[0] == ACTIVE, "after the collector")
    # Blocked devices reach the notice page through any plain web address.
    web(server, "0.0.0.0", 80, "site")
    web(server, "0.0.0.0", 8080, "other")
    web(None, GATEWAY, 8080, "notice")
    assert visit(people["paid"], SERVER) == f"site 10.66.0.11 {SERVER}" and visit(people["blocked"], SERVER) is None
    assert visit(people["blocked"], GATEWAY, 8080) == f"notice 10.66.0.15 {GATEWAY}"
    for ns, where, who in ((server, "0.0.0.0", "far"), (None, GATEWAY, "router")):
        ready(subprocess.Popen([*inside(ns), sys.executable, "-c", NAMES, where, who], stdout=subprocess.PIPE))
    assert names_from(people["blocked"], SERVER, GATEWAY) == ["", "router " + GATEWAY]
    process.terminate()
    assert process.wait(timeout=15) == 0
    process = start("policy", GATEWAY, "8080")
    until(lambda: mode()[0] == ACTIVE and "chain answer" in listing(), "notice rules")
    before = used().get(50, 0)
    table = [line for line in listing().splitlines() if "handle" in line]
    for name in ("blocked", "stranger"):
        source = "10.66.0.1%d" % OWNER[name]
        for host in (SERVER, "198.51.100.7"):  # The second one does not exist.
            assert visit(people[name], host) == f"notice {source} {host}", (name, host, listing())
        assert visit(people[name], GATEWAY, 8080) == f"notice {source} {GATEWAY}"
        assert visit(people[name], SERVER, 8080) is None and not reaches(people[name], SERVER, 1)
    assert visit(people["paid"], SERVER) == f"site 10.66.0.11 {SERVER}"
    assert visit(people["paid"], SERVER, 8080) == f"other 10.66.0.11 {SERVER}"
    assert visit(home, SERVER) == f"site 10.77.0.2 {SERVER}"
    # A check begins with a name. Blocked devices get it whichever server they ask, everybody else from the one asked.
    for name in ("blocked", "stranger"):
        hosts = (SERVER, "8.8.8.8", GATEWAY, "198.51.100.7")
        assert names_from(people[name], *hosts) == ["router " + host for host in hosts], (name, listing())
    assert names_from(people["paid"], SERVER, GATEWAY) == ["far " + SERVER, "router " + GATEWAY]
    assert names_from(home, SERVER) == ["far " + SERVER]
    time.sleep(5)  # More than one full comparison and one collector round.
    assert [line for line in listing().splitlines() if "handle" in line] == table, listing()
    assert used().get(50, 0) == before, "the notice was counted as usage"
    # Without its address the router must not send these requests anywhere.
    ip("addr", "add", "10.66.0.3/24", "dev", "br-customer")
    process.terminate()
    assert process.wait(timeout=15) == 0
    process = start("policy", "10.66.0.3", "8080")
    until(lambda: mode()[0] == ACTIVE and "chain answer" in listing(), "second notice address")
    ip("addr", "del", "10.66.0.3/24", "dev", "br-customer")
    until(lambda: "origin" not in listing() and mode()[:2] == (ACTIVE, 1), "notice address gone")
    assert visit(people["blocked"], SERVER) is None and names_from(people["blocked"], SERVER) == [""]
    print("PASS blocked devices get the notice page for any web address and names from any server, nothing else opens, nothing is counted")
    ip("addr", "add", "10.66.0.3/24", "dev", "br-customer")
    until(lambda: "set remind" in listing(), "reminder rules")
    reminder()
    after_expiry()
    ip("addr", "del", "10.66.0.3/24", "dev", "br-customer")
    until(lambda: "origin" not in listing() and mode()[:2] == (ACTIVE, 1), "notice address gone again")
    meter.terminate()
    assert meter.wait(timeout=15) == 0 and not listing("netdev kahaf_usage") and listing().count(" drop") == 5
    print("PASS with the collector in both orders: allowed traffic counted, blocked traffic not")

    # Customers share the line in equal parts, however many connections they open.
    def race(up, *names):
        """Mbit/s of each stream while all of them run"""
        go = build / "go"
        go.unlink(missing_ok=True)
        runs = [speed(home if name == "home" else people[name], up, go) for name in names]
        go.touch()
        return list(map(result, runs))
    process.terminate()
    assert process.wait(timeout=15) == 0
    bad = ([GATEWAY, "8080", "share", "8"], ["share", "8", "-1"], ["share", "10000", "8"], ["share", "8"], ["share", "8x", "8"])
    for args in bad:
        assert subprocess.run([build / "policy", "br-customer", state, runtime, *args], capture_output=True,
                              timeout=10).returncode == 1, args
    ip("route", "add", "default", "via", SERVER, "dev", "wan")
    process = start("policy", GATEWAY, "8080", "share", "16", "12")
    until(lambda: sharing() == 1 and mode()[:2] == (ACTIVE, 1), "shared line")
    assert queues() == ["br-customer", "wan"] and listing().count(" drop") == 5 and "chain answer" in listing()
    access("paid", "grace", "expired", "free")
    for up, total in ((False, 16), (True, 12)):
        *many, one, own = race(up, "paid", "paid", "paid", "grace", "home")
        # Four windows of three seconds do not start in the same moment on a busy machine.
        assert .75 * total < sum(many) + one < 1.06 * total and .4 * total < one < .6 * total and own > 40, (up, many, one, own)
        print(f"PASS {total} Mbit/s {'up' if up else 'down'} shared: three connections {sum(many):.1f}, "
              f"one connection {one:.1f}, personal {own:.0f}")
    edit("rate", OWNER["grace"], 0, 0, 1)
    until(lambda: "prio 0" in subprocess.check_output(["tc", "class", "show", "dev", "wan"]).decode(), "priority")
    until(lambda: sharing() == 1, "shared again")
    for up, total in ((False, 16), (True, 12)):
        *many, one = race(up, "paid", "paid", "grace")
        # Four customers hold an eighth each. The rest goes to the first in line,
        # except in moments when a busy test machine lets that sender pause.
        assert .65 * total < one and .08 * total < sum(many) < .35 * total, (up, many, one)
    assert race(False, "paid")[0] > 12  # Nobody waits for an idle customer.
    edit("rate", OWNER["grace"], 0, 0)
    print("PASS a customer with high priority goes first and the others keep their part")

    # Repair, a lost line and other people's queues. Access never depends on it.
    until(lambda: sharing() == 1, "normal again")
    subprocess.run(["tc", "qdisc", "del", "dev", "br-customer", "root"], check=True, timeout=10)
    # The repair ends with the class table, after the queues.
    until(lambda: queues() == ["br-customer", "wan"] and "map lane" in listing("netdev kahaf_share"), "queue repaired")
    nft("delete table netdev kahaf_share\n")
    until(lambda: "map lane" in listing("netdev kahaf_share"), "classes repaired")
    ip("route", "del", "default")
    until(lambda: sharing() == 4 and queues() == ["br-customer"], "no line")
    ip("link", "set", "wan", "txqueuelen", "3")  # As on PPPoE.
    ip("route", "add", "default", "via", SERVER, "dev", "wan")
    until(lambda: sharing() == 1 and queues() == ["br-customer", "wan"], "line back")
    # Personal traffic has no class. It must not wait in a queue of three packets.
    direct = subprocess.check_output(["tc", "qdisc", "show", "dev", "wan", "root"], timeout=10).decode()
    assert "direct_qlen 1000" in direct, direct
    ip("link", "set", "wan", "txqueuelen", "1000")
    rules = listing()
    kill()
    assert listing() == rules and queues() == ["br-customer", "wan"]
    subprocess.run(["tc", "qdisc", "replace", "dev", "wan", "root", "handle", "7:", "tbf", "rate", "900mbit",
                    "burst", "200k", "latency", "50ms"], check=True, timeout=10)
    process = start("policy", "share", "16", "12")
    until(lambda: sharing() == 3 and mode()[:2] == (ACTIVE, 1), "foreign queue")
    assert not queues() and not listing("netdev kahaf_share")
    assert "tbf 7: root" in subprocess.check_output(["tc", "qdisc", "show", "dev", "wan"]).decode()
    access("paid", "grace", "expired", "free")
    subprocess.run(["tc", "qdisc", "del", "dev", "wan", "root"], check=True, timeout=10)
    until(lambda: sharing() == 1, "after the foreign queue")
    kill()
    process = start("policy")
    until(lambda: mode()[:2] == (ACTIVE, 1), "without sharing")
    assert not queues() and not listing("netdev kahaf_share") and sharing() == 0
    ip("route", "del", "default")
    print("PASS repaired queues, a lost line and another program's queue. Access rules stay in place")

    # Flow offloading can bypass the rules. Keep them, but say so.
    flow = "table inet other {\n flowtable fast { hook ingress priority 0; devices = { wan }; }\n}\n"
    if subprocess.run(["nft", "-f", "-"], input=flow.encode(), stderr=subprocess.DEVNULL, timeout=10).returncode:
        print("SKIP live flow table: this kernel has none. The unit test covers its report")
    else:
        until(lambda: mode()[:2] == (OFFLOAD, 1), "offload")
        assert not reaches(people["blocked"], SERVER, 2)
        nft("delete table inet other\n")
        until(lambda: mode()[0] == ACTIVE, "offload removed")
        print("PASS flow offloading is reported and the rules stay")

    process.terminate()
    assert process.wait(timeout=15) == 0
    assert subprocess.check_output(["nft", "list", "tables"]).decode() == "table inet fw4\n"
    assert sorted(p.name for p in state.iterdir()) == ["billing.db", "hours.db", "usage.db"]
    access(*names)
    if not IPV6:
        print("SKIP IPv6 packets: this kernel has no IPv6")
    print("PASS clean stop: only the firewall is left and everybody is online")
finally:
    for p in reversed(children):
        if p.poll() is None:
            p.kill()
            p.wait(timeout=5)
