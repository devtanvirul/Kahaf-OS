"""Collector against real nftables and forwarded packets.

Runs as root in an empty network namespace that acts as the router. The
customers and the server are peers in their own namespaces. The rows are
synthetic. The program under test uses short intervals, nothing else.
"""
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
state, runtime = build / "state", build / "runtime"
A, B, C, D = (f"02:ab:00:00:00:0{i}" for i in range(1, 5))
SERVER, GATEWAY = "192.0.2.2", "10.66.0.1"
children = []

IPV6 = Path("/proc/net/if_inet6").exists()  # The router's own addresses are fd66::1 and fd99::1.
SERVER6 = "fd99::2"
ECHO = """
import socket, sys
six = sys.argv[1] == "6"
s = socket.socket(socket.AF_INET6 if six else socket.AF_INET, socket.SOCK_DGRAM)
if six: s.setsockopt(socket.IPPROTO_IPV6, socket.IPV6_V6ONLY, 1)
s.bind(("::" if six else "0.0.0.0", 7000))
print("ready", flush=True)
while True:
    data, peer = s.recvfrom(65535)
    n = int.from_bytes(data[:2], "big")
    if n: s.sendto(bytes(n), peer)
"""
# Exact datagrams: each one asks for a reply of a chosen size.
SEND = """
import socket, sys
host, count, up, down = sys.argv[1], *map(int, sys.argv[2:])
s = socket.socket(socket.AF_INET6 if ":" in host else socket.AF_INET, socket.SOCK_DGRAM)
s.settimeout(5)
for _ in range(count):
    s.sendto(down.to_bytes(2, "big") + bytes(up - 2), (host, 7000))
    if down: assert len(s.recv(65535)) == down
"""


def ip(*args, ns=None):
    enter = ["nsenter", "-t", str(ns.pid), "-n"] if ns else []
    subprocess.run([*enter, "ip", *args], check=True, timeout=10)


def nft(text):
    subprocess.run(["nft", "-f", "-"], input=text.encode(), check=True, timeout=10)


def listing(table):
    out = subprocess.run(["nft", "-a", "list", "table", *table.split()], capture_output=True, timeout=10)
    return out.stdout.decode() if not out.returncode else ""


def peer(name, address, gateway, mac=None, six=None):
    ns = subprocess.Popen(["unshare", "--net", "sh", "-c", "echo ready; exec sleep 600"], stdout=subprocess.PIPE)
    children.append(ns)
    assert ns.stdout.readline() == b"ready\n"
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


def echo(ns=None, family="4"):
    enter = ["nsenter", "-t", str(ns.pid), "-n"] if ns else []
    p = subprocess.Popen([*enter, sys.executable, "-c", ECHO, family], stdout=subprocess.PIPE)
    children.append(p)
    assert p.stdout.readline() == b"ready\n"


def send(ns, count, up, down, host=SERVER):
    """Returns the exact IP bytes in each direction."""
    subprocess.run(["nsenter", "-t", str(ns.pid), "-n", sys.executable, "-c", SEND, host,
                    str(count), str(up), str(down)], check=True, timeout=30)
    header = 48 if ":" in host else 28  # IP and UDP
    return count * (up + header), count * (down + header) if down else 0


def edit(*args):
    subprocess.run([build / "edit", state / "billing.db", *map(str, args)], check=True, timeout=10,
                   user=UID, group=GID, extra_groups=[], umask=0o077)


def query(sql, *args):
    for _ in range(100):
        try:
            db = sqlite3.connect((state / "usage.db").as_uri() + "?mode=ro", uri=True, timeout=5)
            try:
                return db.execute(sql, args).fetchall()
            finally:
                db.close()
        except sqlite3.OperationalError:
            time.sleep(.1)
    raise AssertionError(sql)


def totals():
    """Bytes per device over all days, checked against the account rows."""
    # One statement, so that a batch stored in between cannot split the answer.
    every = query("SELECT device,customer,sum(up),sum(down) FROM usage_daily GROUP BY device,customer")
    rows = {}
    for device, customer, up, down in every:
        if device:
            rows.setdefault(device, []).append((device, customer, up, down))
    rows = [(d, r[0][1], sum(x[2] for x in r), sum(x[3] for x in r)) for d, r in rows.items()]
    accounts = [r[1:] for r in every if not r[0]]
    for owner, up, down in accounts:
        assert (up, down) == (sum(r[2] for r in rows if r[1] == owner), sum(r[3] for r in rows if r[1] == owner))
    return {r[0]: (r[2], r[3]) for r in rows}


def until(check, what, seconds=30):
    limit = time.monotonic() + seconds
    while not check():
        assert process.poll() is None, (what, process.returncode)
        assert time.monotonic() < limit, (what, totals() if (state / "usage.db").exists() else None,
                                          listing("netdev kahaf_usage"))
        time.sleep(.1)


def ready(devices):
    """Every active stream has its first reading and a counter."""
    def check():
        rows = query("SELECT count(*) FROM usage_cursor WHERE device NOT IN (SELECT device FROM usage_retired)")
        return rows == [(devices,)] and mode() == (1, devices)
    until(check, f"{devices} devices")


def mode():
    try:
        data = (runtime / "traffic.state").read_bytes()
    except FileNotFoundError:
        return 0, 0
    return int.from_bytes(data[24:28], sys.byteorder), int.from_bytes(data[28:32], sys.byteorder)


def watch(interval, age=0, owner=UID):
    """What the panel writes while a page with speeds is open."""
    file = runtime / "live.want"
    file.unlink(missing_ok=True)
    beat = time.clock_gettime_ns(time.CLOCK_BOOTTIME) // 1000000 - age
    file.write_bytes(b"KWANT01\0" + beat.to_bytes(8, sys.byteorder, signed=True) + interval.to_bytes(8, sys.byteorder))
    file.chmod(0o600)
    os.chown(file, owner, owner)
    return time.monotonic()


def speeds():
    try:
        data = (runtime / "live.state").read_bytes()
    except FileNotFoundError:
        return None
    n = lambda at, size: int.from_bytes(data[at:at + size], sys.byteorder)
    assert data[:8] == b"KLIVE01\0" and len(data) == 32 + 32 * n(24, 4)
    rows = {data[k:k + 6].hex(":"): [n(k + 8, 8), n(k + 16, 8), n(k + 24, 8)] for k in range(32, len(data), 32)}
    return {"stamp": n(8, 8), "serial": n(16, 4), "elapsed": n(20, 4), "settling": n(28, 4),
            "owners": {mac: row[0] for mac, row in rows.items()}, "rows": {mac: row[1:] for mac, row in rows.items()}}


def start(program="traffic"):
    # A killed collector leaves its state until it expires. Wait for a new one.
    (runtime / "traffic.state").unlink(missing_ok=True)
    p = subprocess.Popen([build / program, "br-customer", state, runtime],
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


def expect(device, up, down):
    """The stored totals reach the exact value and do not go past it."""
    until(lambda: totals().get(device, (0, 0)) >= (up, down), f"device {device} {up} {down}")
    assert totals()[device] == (up, down), (device, totals(), (up, down))


def bridge():
    ip("link", "add", "br-customer", "type", "bridge")
    for port in ("cust1", "cust2"):
        ip("link", "set", port, "master", "br-customer")
    ip("addr", "add", GATEWAY + "/24", "dev", "br-customer")
    if IPV6:
        ip("addr", "add", "fd66::1/64", "dev", "br-customer", "nodad")
    ip("link", "set", "br-customer", "up")


try:
    ip("link", "set", "lo", "up")
    one = peer("cust1", "10.66.0.11/24", GATEWAY, A, ("fd66::11/64", "fd66::1"))
    two = peer("cust2", "10.66.0.12/24", GATEWAY, B, ("fd66::12/64", "fd66::1"))
    server = peer("wan", SERVER + "/24", "192.0.2.1", six=(SERVER6 + "/64", "fd99::1"))
    ip("addr", "add", "192.0.2.1/24", "dev", "wan")
    bridge()
    Path("/proc/sys/net/ipv4/ip_forward").write_text("1")
    # A stand-in for the router's own firewall. The collector must not touch it.
    firewall = """table inet fw4 {
        chain forward { type filter hook forward priority 0; policy accept; ct state established accept; }
        chain post { type nat hook postrouting priority 100; policy accept; oifname "wan" masquerade; }
    }
    """
    nft(firewall)
    protected = listing("inet fw4")
    echo(server)
    echo()
    if IPV6:
        ip("addr", "add", "fd99::1/64", "dev", "wan", "nodad")
        Path("/proc/sys/net/ipv6/conf/all/forwarding").write_text("1")
        echo(server, "6")
        echo(family="6")
    for path in (state, runtime):
        path.mkdir(mode=0o700)
        os.chown(path, UID, GID)
    edit("enroll", 1, 0)
    edit("enroll", 2, 0)
    edit("attach", 1, 11, A.replace(":", "").upper())
    edit("attach", 2, 21, B.replace(":", "").upper())

    # Wrong arguments and a missing interface role never start.
    for args in (["lo", state, runtime], ["br-customer", "state", runtime], ["br-customer", build, runtime]):
        assert subprocess.run([build / "untouched", *args], capture_output=True, timeout=10).returncode == 1
    # The untouched build waits for a synchronized clock and creates nothing.
    synced = subprocess.run([sys.executable, "-c", "import ctypes; b=ctypes.create_string_buffer(512); "
                             "raise SystemExit(ctypes.CDLL(None).adjtimex(b))"]).returncode not in (5, 255)
    process = start("untouched")
    until(lambda: mode()[0] == (1 if synced else 2), "production clock check")
    assert (state / "usage.db").exists() == synced and bool(listing("netdev kahaf_usage")) == synced
    process.terminate()
    assert process.wait(timeout=15) == 0 and not (runtime / "traffic.state").exists()
    (state / "usage.db").unlink(missing_ok=True)
    print("PASS production build clock check: system clock", "synchronized" if synced else "not synchronized, waits")

    # A stale table from a crashed run disappears at the start.
    nft("table netdev kahaf_usage {\n counter u1 { packets 9 bytes 99999 }\n}\n")
    process = start()
    ready(2)
    rules = listing("netdev kahaf_usage")
    assert "99999" not in rules
    chains = re.findall(r"hook (\w+) device \"([\w-]+)\" priority [^;]+; policy (\w+);", rules)
    assert chains == [("ingress", "br-customer", "accept"), ("egress", "br-customer", "accept")], rules
    assert not re.search(r"\b(drop|reject|queue|mark|[sd]nat|masquerade|redirect|dup|fwd|goto|jump|limit|notrack|return)\b", rules)
    assert set(re.findall(r"(\w+) # handle", re.sub(r".*(counter name|\{ #).*", "", rules))) <= {"accept"}
    assert listing("inet fw4") == protected
    parent, worker = status(process.pid), status(child(process.pid))
    assert parent["Uid"].split() == ["65534"] * 4 and parent["Groups"].strip() == ""
    assert all(int(parent[k], 16) == 1 << 12 for k in ("CapEff", "CapPrm", "CapInh", "CapBnd", "CapAmb"))
    assert worker["Uid"].split() == [str(UID)] * 4 and worker["Gid"].split() == [str(GID)] * 4
    assert all(not int(worker[k], 16) for k in ("CapEff", "CapPrm", "CapInh", "CapBnd", "CapAmb"))
    assert parent["NoNewPrivs"].strip() == worker["NoNewPrivs"].strip() == "1"
    assert (state / "usage.db").stat().st_mode & 0o777 == 0o600 and (state / "usage.db").stat().st_uid == UID
    print("PASS two unprivileged processes and one table that can only count")

    second = subprocess.run([build / "traffic", "br-customer", state, runtime], capture_output=True, timeout=15)
    assert second.returncode == 1 and b"already running" in second.stderr
    assert listing("netdev kahaf_usage")

    # Exact bytes both ways, separate customers, NAT on the uplink.
    a = list(send(one, 40, 1000, 300))
    b = list(send(two, 25, 64, 1400))
    # Traffic to the router and between customers on the bridge is not forwarded.
    send(one, 30, 900, 900, GATEWAY)
    subprocess.run(["nsenter", "-t", str(one.pid), "-n", "ping", "-c", "2", "-i", ".2", "-s", "500", GATEWAY],
                   stdout=subprocess.DEVNULL, check=True, timeout=10)
    subprocess.run(["nsenter", "-t", str(one.pid), "-n", "ping", "-c", "2", "-i", ".2", "-s", "500", "10.66.0.12"],
                   stdout=subprocess.DEVNULL, check=True, timeout=10)
    expect(11, *a)
    expect(21, *b)
    time.sleep(9)
    assert totals() == {11: tuple(a), 21: tuple(b)}
    print("PASS exact bytes in both directions for two customers, router and local traffic excluded")

    # Speeds are read only while somebody asks. They hold the same bytes.
    assert not (runtime / "live.state").exists()
    asked = watch(1)
    until(lambda: speeds() and speeds()["elapsed"], "first speeds")
    seen, sums, spans = {speeds()["serial"]}, {A: [0, 0], B: [0, 0]}, []
    moment, sent = time.monotonic(), None
    while time.monotonic() < moment + 7:
        if sent is None and time.monotonic() > moment + 1.5:
            sent = send(one, 60, 1000, 700), send(two, 9, 1200, 64)
        now = speeds()
        if now["serial"] not in seen:
            seen.add(now["serial"])
            spans.append(now["elapsed"])
            assert now["owners"] == {A: 1, B: 2} and not now["settling"]
            for mac in sums:
                sums[mac] = [sums[mac][i] + now["rows"][mac][i] for i in range(2)]
        asked = watch(1) if time.monotonic() > asked + 2 else asked
        time.sleep(.05)
    a, b = [a[i] + sent[0][i] for i in range(2)], [b[i] + sent[1][i] for i in range(2)]
    assert sums == {A: list(sent[0]), B: list(sent[1])}, (sums, sent)
    assert 6 <= len(spans) <= 8 and all(900 <= span <= 1300 for span in spans), spans
    # Another interval counts from now on, and an old or foreign request does nothing.
    watch(2)
    until(lambda: 1900 <= speeds()["elapsed"] <= 2300, "two seconds")
    watch(1, age=60000)
    until(lambda: not (runtime / "live.state").exists(), "the end of the readings")
    for bad in ({"interval": 0}, {"interval": 301}, {"age": -5000}, {"owner": 0}):
        watch(**{"interval": 1, **bad})
        time.sleep(1.3)
        assert not (runtime / "live.state").exists(), bad
    expect(11, *a)
    expect(21, *b)
    # A store that is being written has a journal for a moment. The parts of the day are saved later.
    until(lambda: {p.name for p in state.iterdir()} <= {"billing.db", "hours.db", "usage.db"}, "nothing else saved")
    print("PASS live speeds: exact bytes, chosen interval, only while asked for, totals unchanged")

    # The kernel routes a frame with VLAN ID 0 like one without a tag. Other tags belong to another interface.
    link = subprocess.check_output(["ip", "link", "show", "br-customer"]).decode()
    head = bytes.fromhex((re.search(r"link/ether (\S+)", link)[1] + A).replace(":", ""))
    frames = [head + bytes.fromhex(tag) + b"\x08\0" + bytes.fromhex("450003e80000400040110000") +
              socket.inet_aton("10.66.0.11") + socket.inet_aton(to) + bytes(980)
              for tag, to in (("81000000", SERVER), ("88a80000", SERVER), ("81000000", GATEWAY), ("8100000a", SERVER))]
    subprocess.run(["nsenter", "-t", str(one.pid), "-n", sys.executable, "-c", "import socket, sys\n"
                    "s = socket.socket(socket.AF_PACKET, socket.SOCK_RAW)\ns.bind(('eth0', 0))\n"
                    "for frame in sys.argv[1:]: s.send(bytes.fromhex(frame))", *(f.hex() for f in frames)],
                   check=True, timeout=10)
    a[0] += 2000
    expect(11, *a)
    print("PASS uploads with VLAN ID 0 are counted, those of another VLAN are not")

    if IPV6:
        got = send(one, 20, 800, 1100, SERVER6)
        a = [a[i] + got[i] for i in range(2)]
        got = send(two, 15, 400, 90, SERVER6)
        b = [b[i] + got[i] for i in range(2)]
        send(one, 10, 900, 900, "fd66::1")
        expect(11, *a)
        expect(21, *b)
        time.sleep(9)
        assert totals() == {11: tuple(a), 21: tuple(b)}
        print("PASS exact IPv6 bytes in both directions, router traffic excluded")
    else:
        print("SKIP IPv6 counting: this kernel has no IPv6")

    # A firewall reload in the middle changes nothing.
    epochs = query("SELECT device,epoch FROM usage_cursor ORDER BY device")
    got = send(one, 10, 500, 500)
    nft("delete table inet fw4\n" + firewall)
    more = send(one, 10, 500, 500)
    a = [a[i] + got[i] + more[i] for i in range(2)]
    expect(11, *a)
    assert query("SELECT device,epoch FROM usage_cursor ORDER BY device") == epochs
    print("PASS firewall reload keeps the counters")

    # Kill the pair. The stale table must not be counted twice.
    worker = child(process.pid)
    process.kill()
    process.wait(timeout=10)
    until_gone = time.monotonic() + 10
    while running(worker):
        assert time.monotonic() < until_gone
        time.sleep(.05)
    assert listing("netdev kahaf_usage")
    before = totals()
    send(one, 50, 1000, 1000)  # Lost, and must stay lost.
    process = start()
    ready(2)
    assert totals() == before
    got = send(one, 12, 200, 100)
    a = [a[i] + got[i] for i in range(2)]
    expect(11, *a)
    assert query("SELECT epoch FROM usage_cursor WHERE device=11")[0][0] == epochs[0][1] + 1
    assert query("SELECT DISTINCT device FROM usage_gap ORDER BY device") == [(11,), (21,)]
    print("PASS killed collector restarts without counting twice")

    # Killing only the child ends the service and removes the table.
    os.kill(child(process.pid), signal.SIGKILL)
    assert process.wait(timeout=15) == 1 and not listing("netdev kahaf_usage")
    process = start()
    ready(2)

    # Somebody removes, resets or edits the table.
    def epoch():
        return query("SELECT epoch FROM usage_cursor WHERE device=11")[0][0]
    for change in ("delete table netdev kahaf_usage", "flush ruleset",
                   "flush chain netdev kahaf_usage download",
                   "delete element netdev kahaf_usage up { %s }" % A):
        old = epoch()
        nft(change + "\n")
        if "ruleset" in change:
            nft(firewall)
        until(lambda: epoch() > old, change)
        got = send(one, 6, 700, 70)
        a = [a[i] + got[i] for i in range(2)]
        expect(11, *a)
    print("PASS removed, flushed and edited table is noticed and replaced")

    # The interface is recreated, as a network restart does.
    old = epoch()
    ip("link", "del", "br-customer")
    time.sleep(3)
    bridge()
    until(lambda: epoch() > old, "interface")
    got = send(one, 6, 700, 70)
    a = [a[i] + got[i] for i in range(2)]
    expect(11, *a)
    print("PASS recreated interface")

    # Replace a device while counting, then give the old address away.
    edit("replace", 1, 11, C.replace(":", "").upper())
    until(lambda: re.search(rf'{C} : "u\d+"', listing("netdev kahaf_usage")), "replacement")
    until(lambda: query("SELECT binding FROM usage_source WHERE device=11") != [(1,)] and mode() == (1, 2), "binding")
    send(one, 20, 1000, 1000)  # Still the old address, now nobody's.
    ip("link", "set", "eth0", "address", C, ns=one)
    ip("route", "replace", "default", "via", GATEWAY, ns=one)
    got = send(one, 9, 333, 222)
    a = [a[i] + got[i] for i in range(2)]
    expect(11, *a)
    edit("attach", 2, 22, A.replace(":", "").upper())
    ready(3)
    ip("link", "set", "eth0", "address", A, ns=two)
    ip("route", "replace", "default", "via", GATEWAY, ns=two)
    got = send(two, 7, 100, 50)
    expect(22, *got)
    edit("detach", 2, 22)
    until(lambda: query("SELECT state FROM usage_retired WHERE device=22") == [(2,)], "detach")
    send(two, 7, 100, 50)
    ip("link", "set", "eth0", "address", B, ns=two)
    ip("route", "replace", "default", "via", GATEWAY, ns=two)
    got = send(two, 11, 640, 640)
    b = [b[i] + got[i] for i in range(2)]
    expect(21, *b)
    assert totals()[11] == tuple(a) and totals()[22][0] == 7 * 128
    print("PASS device replacement, transfer and removal credit the right customer")

    # Flow offloading makes counters unreliable, so recording stops.
    flow = "table inet other {\n flowtable fast { hook ingress priority 0; devices = { wan }; }\n}\n"
    if subprocess.run(["nft", "-f", "-"], input=flow.encode(), stderr=subprocess.DEVNULL, timeout=10).returncode:
        print("SKIP live flow table: this kernel has none. The unit test covers its listing")
    else:
        until(lambda: mode()[0] == 3, "offload")
        assert not listing("netdev kahaf_usage")
        nft("delete table inet other\n")
        ready(2)
        print("PASS flow offloading stops recording, and it resumes afterwards")

    # A clean stop stores the last bytes and leaves only the firewall.
    got = send(two, 3, 640, 640)
    b = [b[i] + got[i] for i in range(2)]
    process.terminate()
    assert process.wait(timeout=15) == 0
    assert totals()[21] == tuple(b) and totals()[11] == tuple(a)
    assert not listing("netdev kahaf_usage") and not (runtime / "traffic.state").exists()
    tables = subprocess.check_output(["nft", "list", "tables"]).decode()
    assert tables == "table inet fw4\n"
    assert sorted(p.name for p in state.iterdir()) == ["billing.db", "hours.db", "usage.db"]
    assert (state / "hours.db").stat().st_mode & 0o777 == 0o600
    # Parts of the day never hold more than the totals. A kill lost some of them.
    with sqlite3.connect(state / "hours.db") as conn:
        parts = {row[0]: row[1:] for row in conn.execute("SELECT customer,sum(up),sum(down) FROM hour GROUP BY customer")}
    conn.close()
    whole = {row[0]: row[1:] for row in query("SELECT customer,sum(up),sum(down) FROM usage_daily WHERE device=0 GROUP BY customer")}
    assert parts.pop(0) == (0, 0) and parts.keys() <= whole.keys() and any(parts.values()), parts
    assert all(0 <= parts[c][i] <= whole[c][i] for c in parts for i in range(2)), (parts, whole)
    assert query("PRAGMA integrity_check") == [("ok",)]
    print("PASS clean stop: final reading stored, table removed, firewall unchanged")
finally:
    for p in reversed(children):
        if p.poll() is None:
            p.kill()
            p.wait(timeout=5)
