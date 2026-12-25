"""Another address server on the customer network, against real nftables and a real bridge.

Runs as root in an empty network namespace that acts as the router. A phone on
Wi-Fi, a customer router on a socket and a foreign router on another socket are
peers in their own namespaces. All three speak just enough DHCP.
"""
import os
from pathlib import Path
import signal
import socket
import subprocess
import sys
import time

build = Path(sys.argv[1])
if socket.if_nameindex() != [(1, "lo")] or os.readlink("/proc/self/ns/net") == sys.argv[2]:
    raise RuntimeError("Expected an empty disposable network namespace")
UID = GID = 41873
state, runtime, radio = build / "state", build / "runtime", build / "radio"
OFF, BLOCKED, WATCHED, FAILED = range(4)
DHCP, SIX, ADDRESS = 1, 2, 3
FOREIGN = "02:00:00:00:00:50"
children, process = [], None

# Answers every question for an address at once, like a router with its own DHCP server.
SERVER = """
import socket, sys
s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
s.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1)
s.setsockopt(socket.SOL_SOCKET, socket.SO_BINDTODEVICE, sys.argv[1].encode())
s.bind(("0.0.0.0", 67))
me, prefix = socket.inet_aton(sys.argv[2]), sys.argv[2].rsplit(".", 1)[0]
print("ready", flush=True)
while True:
    q, peer = s.recvfrom(2048)
    offer = b"\\2" + q[1:16] + socket.inet_aton(prefix + ".98") + me + q[24:236] + bytes([99, 130, 83, 99, 53, 1, 2, 54, 4]) + me + b"\\xff"
    s.sendto(offer, ("255.255.255.255", 68))
"""
# Who offers an address? Listens for a second, so that every answer counts.
CLIENT = """
import os, socket, sys, time
s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
s.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1)
s.setsockopt(socket.SOL_SOCKET, socket.SO_BINDTODEVICE, b"eth0")
s.bind(("0.0.0.0", 68))
xid = os.urandom(4)
s.sendto(bytes([1, 1, 6, 0]) + xid + bytes([0, 0, 128, 0]) + bytes(224) + bytes([99, 130, 83, 99, 53, 1, 1, 255]), ("255.255.255.255", 67))
end, found = time.monotonic() + 1, set()
while time.monotonic() < end:
    s.settimeout(max(.01, end - time.monotonic()))
    try: r = s.recv(2048)
    except socket.timeout: break
    if r[4:8] == xid: found.add(socket.inet_ntoa(r[20:24]))
print(" ".join(sorted(found)))
"""
# Sends whole frames, and shows which of them arrive somewhere else.
SEND = """
import socket, sys
s = socket.socket(socket.AF_PACKET, socket.SOCK_RAW)
s.bind(("eth0", 0))
for one in sys.argv[1:]: s.send(bytes.fromhex(one))
"""
HEAR = """
import socket, sys, time
s = socket.socket(socket.AF_PACKET, socket.SOCK_RAW, socket.htons(3))
s.bind(("eth0", 0))
print("ready", flush=True)
end = time.monotonic() + 1.5
got = set()
while time.monotonic() < end:
    s.settimeout(max(.01, end - time.monotonic()))
    try: r = s.recv(2048)
    except socket.timeout: break
    got |= {word for word in (b"kahaf-one", b"kahaf-two", b"kahaf-tri", b"kahaf-for", b"kahaf-fiv", b"kahaf-six") if word in r}
print(" ".join(sorted(one.decode()[6:] for one in got)))
"""


def inside(ns):
    return ["nsenter", "-t", str(ns.pid), "-n"] if ns else []


def ip(*args, ns=None):
    subprocess.run([*inside(ns), "ip", *args], check=True, timeout=10)


def ready(p):
    children.append(p)
    assert p.stdout.readline() == b"ready\n"
    return p


def peer(name, mac, address=None):
    ns = ready(subprocess.Popen(["unshare", "--net", "sh", "-c", "echo ready; exec sleep 900"], stdout=subprocess.PIPE))
    plug(ns, name, mac, address)
    return ns


def plug(ns, name, mac, address=None):
    ip("link", "add", "dev", name, "type", "veth", "peer", "name", "eth0", "netns", str(ns.pid))
    ip("link", "set", "eth0", "address", mac, ns=ns)
    # A real client reads its answers before it has an address. This one uses a
    # plain socket, and Ubuntu drops packets from a sender without a route.
    subprocess.run([*inside(ns), "sh", "-c", "echo 0 | tee /proc/sys/net/ipv4/conf/all/rp_filter > /proc/sys/net/ipv4/conf/eth0/rp_filter"],
                   check=True, timeout=10)
    if address:
        ip("addr", "add", address, "dev", "eth0", ns=ns)
    ip("link", "set", "eth0", "up", ns=ns)
    ip("link", "set", "dev", name, "master", "br-customer", "up")
    forwarding(name)


def forwarding(*ports):
    """The kernel opens a port up to a second after its link came up."""
    until(lambda: all(Path(f"/sys/class/net/{p}/brport/state").read_text().strip() == "3" for p in ports), "open ports")


def program(ns, text, *args):
    return ready(subprocess.Popen([*inside(ns), sys.executable, "-c", text, *args], stdout=subprocess.PIPE))


def offers(ns):
    return subprocess.run([*inside(ns), sys.executable, "-c", CLIENT], check=True, capture_output=True, timeout=20).stdout.decode().split()


def frames(*many):
    """What the phone hears of these frames that the foreign router sends."""
    ear = program(phone, HEAR)
    subprocess.run([*inside(foreign), sys.executable, "-c", SEND, *(one.hex() for one in many)], check=True, timeout=10)
    return ear.communicate(timeout=10)[0].decode().split()


def table():
    out = subprocess.run(["nft", "list", "table", "netdev", "kahaf_ports"], capture_output=True, timeout=10)
    return out.stdout.decode() if not out.returncode else ""


def found():
    """mode, and rows of kind, cable or Wi-Fi, port, MAC and address"""
    try:
        data = (runtime / "ports.state").read_bytes()
    except FileNotFoundError:
        return OFF, []
    assert len(data) == 344 and data[:8] == b"KPORTS1\0"
    mode, count = (int.from_bytes(data[i:i + 4], sys.byteorder) for i in (16, 20))
    rows = [data[24 + 40 * i:64 + 40 * i] for i in range(count)]
    return mode, [(r[14], r[15], r[20:36].rstrip(b"\0").decode(), r[8:14].hex(":"), socket.inet_ntoa(r[16:20])) for r in rows]


def until(check, what, seconds=10):
    limit = time.monotonic() + seconds
    while not check():
        assert process is None or process.poll() is None, (what, process.returncode)
        assert time.monotonic() < limit, (what, found(), table())
        time.sleep(.05)


def start(name, how="block", interface="br-customer"):
    p = subprocess.Popen([build / name, interface, state, runtime, how, build / "dhcp.leases"], env={"ASAN_OPTIONS": "detect_leaks=0"})
    children.append(p)
    return p


def stop(p, code=0):
    p.send_signal(signal.SIGTERM)
    assert p.wait(timeout=10) == code
    assert found() == (OFF, []) and not table()


def apart():
    return sorted(p.parts[-3] for p in Path("/sys/class/net").glob("*/brport/isolated") if p.read_text().strip() == "1")


def status(pid):
    return dict(line.split(":\t", 1) for line in Path(f"/proc/{pid}/status").read_text().splitlines() if ":\t" in line)


def ether(kind, rest):
    return b"\xff" * 6 + bytes.fromhex(FOREIGN.replace(":", "")) + kind.to_bytes(2, "big") + rest


def udp4(source, sport, dport, text):
    head = bytes([69, 0]) + (28 + len(text)).to_bytes(2, "big") + bytes([0, 0, 0, 0, 64, 17, 0, 0]) + socket.inet_aton(source) + b"\xff" * 4
    total = sum(int.from_bytes(head[i:i + 2], "big") for i in range(0, 20, 2))
    head = head[:10] + (0xffff - (total + (total >> 16)) % 0x10000).to_bytes(2, "big") + head[12:]
    return (head + sport.to_bytes(2, "big") + dport.to_bytes(2, "big") + (8 + len(text)).to_bytes(2, "big") + bytes(2) + text)


def six(proto, rest):
    link = socket.inet_pton(socket.AF_INET6, "fe80::50"), socket.inet_pton(socket.AF_INET6, "ff02::1")
    return ether(0x86dd, bytes([96, 0, 0, 0]) + len(rest).to_bytes(2, "big") + bytes([proto, 255]) + b"".join(link) + rest)


def arp(address, text):
    who = bytes.fromhex(FOREIGN.replace(":", ""))
    return ether(0x806, bytes([0, 1, 8, 0, 6, 4, 0, 2]) + who + socket.inet_aton(address) + b"\xff" * 6 + socket.inet_aton(address) + text)


def scenario(name):
    global process
    # Three more kinds of what only the router may say, and four that anybody may.
    bad = (ether(0x800, udp4("192.168.0.50", 1067, 68, b"kahaf-one")), six(58, bytes([134, 0, 0, 0]) + bytes(12) + b"kahaf-two"),
           six(17, bytes([2, 35, 2, 34, 0, 17, 0, 0]) + b"kahaf-tri"), arp("10.66.0.1", b"kahaf-for"))
    good = (ether(0x800, udp4("192.168.0.50", 53, 5353, b"kahaf-one")), six(58, bytes([136, 0, 0, 0]) + bytes(20) + b"kahaf-two"),
            ether(0x8100, bytes([0, 7, 8, 0]) + udp4("192.168.0.50", 67, 68, b"kahaf-tri")), arp("192.168.0.50", b"kahaf-for"))
    # Without the program the foreign router reaches the phone. This is the fault.
    heard = offers(phone), offers(shop)
    assert heard == (["10.66.0.1", "192.168.0.50"],) * 2, heard
    assert frames(*bad) == ["for", "one", "tri", "two"]
    process = start(name)
    until(lambda: found()[0] == BLOCKED and table(), "rules")
    assert offers(phone) == ["10.66.0.1"], "the phone still gets a foreign address"
    assert offers(shop) == ["10.66.0.1"], "the customer router still gets a foreign address"
    # Cabled ports are apart, because a switch would not ask the rules.
    assert apart() == ["lan1", "lan2"]
    until(lambda: found()[1] == [(DHCP, 1, "lan2", FOREIGN, "192.168.0.50")], "the foreign server in the panel")
    print("PASS a foreign address server reaches neither Wi-Fi nor another socket, and is named")

    # Names, another VLAN, other ARP and IPv6 must pass.
    heard = frames(*bad), frames(*good)
    assert heard == ([], ["for", "one", "tri", "two"]), heard
    until(lambda: {row[0] for row in found()[1]} == {DHCP, SIX, ADDRESS}, "all kinds")
    assert (ADDRESS, 1, "lan2", FOREIGN, "10.66.0.1") in found()[1] and (SIX, 1, "lan2", FOREIGN, "0.0.0.0") in found()[1]
    print("PASS IPv6 routers and a copy of the router's address are stopped, everything else passes")

    # Wi-Fi restarts, a port moves, somebody deletes the table, the network restarts.
    before = found()[1]
    ip("link", "del", "dev", "wlan0")
    until(lambda: "wlan0" not in table(), "a port that left")
    plug(phone, "wlan0", "02:00:00:00:00:98")
    until(lambda: "wlan0" in table(), "a port that came back")
    assert offers(phone) == ["10.66.0.1"] and {row[0] for row in found()[1]} == {row[0] for row in before}
    subprocess.run(["nft", "delete", "table", "netdev", "kahaf_ports"], check=True)
    until(table, "the table again")
    subprocess.run(["bridge", "link", "set", "dev", "lan1", "isolated", "off"], check=True)
    until(lambda: apart() == ["lan1", "lan2"], "ports apart again")
    ip("link", "set", "dev", "br-customer", "down")
    ip("link", "set", "dev", "br-customer", "up")
    forwarding("wlan0", "lan1", "lan2")
    assert offers(phone) == ["10.66.0.1"]
    print("PASS ports that come and go, a deleted table and a restarted network")

    pids = [process.pid, *map(int, Path(f"/proc/{process.pid}/task/{process.pid}/children").read_text().split())]
    assert len(pids) == 2
    assert [status(p)["Uid"].split()[1] for p in pids] == ["65534", str(UID)]
    assert [int(status(p)["CapEff"], 16) for p in pids] == [1 << 12, 0]
    stop(process)
    process = None
    assert apart() == [] and offers(phone) == ["10.66.0.1", "192.168.0.50"]
    print("PASS reduced rights, and a stop puts everything back")

    process = start(name, "watch")
    until(lambda: found()[0] == WATCHED, "watching")
    assert offers(phone) == ["10.66.0.1", "192.168.0.50"] and apart() == []
    until(lambda: len(found()[1]) == 1 and found()[1][0][0] == DHCP, "the server in the panel")
    stop(process)

    # A killed program leaves its rules, and the next one takes over.
    process = start(name)
    until(lambda: found()[0] == BLOCKED, "rules")
    process.kill()
    process.wait()
    assert offers(phone) == ["10.66.0.1"]
    process = None
    until(lambda: not (runtime / "ports.state").exists(), "end of the writer")
    process = start(name)
    until(lambda: found()[0] == BLOCKED, "rules after a crash")
    second = start(name)
    assert second.wait(timeout=10) == 1 and offers(phone) == ["10.66.0.1"]
    # The customer network can come later than the program, or not at all.
    stop(process)
    process = start(name, interface="br-later")
    time.sleep(1)
    assert found() == (OFF, []) and process.poll() is None
    stop(process)
    process = None
    subprocess.run(["bridge", "link", "set", "dev", "lan1", "isolated", "off"], check=True)
    subprocess.run(["bridge", "link", "set", "dev", "lan2", "isolated", "off"], check=True)
    print("PASS watching only, a crash, a second start and a missing network")


for directory in (state, runtime):
    directory.mkdir(mode=0o700)
    os.chown(directory, UID, GID)
radio.mkdir()
(radio / "wlan0").touch()
try:
    ip("link", "set", "lo", "up")
    # A machine with Docker sends bridged packets through its firewall as well. OpenWrt does not.
    for one in Path("/proc/sys/net/bridge").glob("bridge-nf-call-*"):
        one.write_text("0")
    ip("link", "add", "dev", "br-customer", "address", "02:00:00:00:00:01", "type", "bridge")
    ip("addr", "add", "10.66.0.1/24", "dev", "br-customer")
    ip("link", "set", "dev", "br-customer", "up")
    phone, shop = peer("wlan0", "02:00:00:00:00:98"), peer("lan1", "02:00:00:00:00:97")
    foreign = peer("lan2", FOREIGN, "192.168.0.50/24")
    program(None, SERVER, "br-customer", "10.66.0.1")
    program(foreign, SERVER, "eth0", "192.168.0.50")
    time.sleep(.5)
    for name in ("ports-release", "ports-sanitized"):
        scenario(name)
finally:
    for p in children:
        if p.poll() is None:
            p.kill()
