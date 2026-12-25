"""An access point that starts a DHCP server when nobody answers it, behind the real dnsmasq.

TP-Link calls this Smart DHCP: in access point mode the device asks for an
address again and again, and gives out its own ones while it hears no answer.
How long it listens is not published. Here it asks every 2 seconds and listens
for one. Runs as root in an empty network namespace that acts as the router.
"""
import os
from pathlib import Path
import select
import socket
import struct
import subprocess
import sys
import time

WAIT, EVERY = 1, 2
AP, WRONG = bytes.fromhex("020000000059"), "192.168.1.234"


def total(data):
    n = sum(int.from_bytes(data[i:i + 2], "big") for i in range(0, len(data), 2))
    n = (n >> 16) + (n & 0xffff)
    return 0xffff - (n + (n >> 16)) % 0x10000


def frame(source, op, xid, mac, kind, offer="0.0.0.0", server="0.0.0.0"):
    text = (bytes([op, 1, 6, 0]) + xid + bytes([0, 0, 128, 0]) + bytes(4) + socket.inet_aton(offer) + bytes(8) + mac + bytes(202) +
            bytes([99, 130, 83, 99, 53, 1, kind]) + (bytes([54, 4]) + socket.inet_aton(server) if op == 2 else b"") + b"\xff")
    text = text.ljust(300, b"\0")
    head = struct.pack("!BBHIBBH4s4s", 69, 0, 28 + len(text), 0, 64, 17, 0, socket.inet_aton(server), b"\xff" * 4)
    head = head[:10] + total(head).to_bytes(2, "big") + head[12:]
    ports = (67, 68) if op == 2 else (68, 67)
    return b"\xff" * 6 + source + b"\x08\0" + head + struct.pack("!HHHH", *ports, 8 + len(text), 0) + text


def plug(name):
    s = socket.socket(socket.AF_PACKET, socket.SOCK_RAW, socket.htons(3))
    s.bind((name, 0))
    return s


def hear(s, end):
    """op, xid, MAC and server of the next DHCP message."""
    while select.select([s], [], [], max(0, end - time.monotonic()))[0]:
        r, where = s.recvfrom(2048)
        if where[2] != socket.PACKET_OUTGOING and len(r) > 285 and r[12:14] == b"\x08\0" and r[23] == 17 and r[36:38] in (b"\0C", b"\0D"):
            return r[42], r[46:50], r[70:76], socket.inet_ntoa(r[26:30])
    return None


def access_point():
    s, on, asked, question = plug("apbr"), False, 0, None
    print("ready", flush=True)
    while True:
        now = time.monotonic()
        if question and now >= asked + WAIT:
            on, question = True, None
        if now >= asked + EVERY:
            asked, question = now, os.urandom(4)
            s.send(frame(AP, 1, question, AP, 1))
        got = hear(s, asked + (WAIT if question else EVERY))
        if got and got[0] == 2 and got[1] == question:
            on, question = False, None
        elif got and got[0] == 1 and on:
            s.send(frame(AP, 2, got[1], got[2], 2, "192.168.1.98", WRONG))


if sys.argv[1] == "ap":
    access_point()

tmp, dnsmasq = sys.argv[1], sys.argv[2]
if socket.if_nameindex() != [(1, "lo")] or os.readlink("/proc/self/ns/net") == sys.argv[3]:
    raise RuntimeError("Expected an empty disposable network namespace")
children, phones = [], 0


def ip(line, ns=None):
    subprocess.run([*(["nsenter", "-t", str(ns.pid), "-n"] if ns else []), "ip", *line.split()], check=True, timeout=10)


def join(s, answers, known):
    """A phone that was never here before asks for an address."""
    global phones
    phones += 1
    mac, xid = bytes([2, 1, 0, 0]) + phones.to_bytes(2, "big"), os.urandom(4)
    known[xid] = time.monotonic()
    answers[xid] = []
    s.send(frame(mac, 1, xid, mac, 1))


def day(*flags):
    """Phones come and go on the router's Wi-Fi and behind the access point. Who answers those behind it, and how late?"""
    leases = os.path.join(tmp, "leases")
    open(leases, "w").close()
    server = subprocess.Popen([dnsmasq, "-k", "-C", "/dev/null", "--port=0", "--user=root", "--pid-file=", "--dhcp-authoritative", "--interface=br-customer",
                               "--bind-dynamic", "--dhcp-range=10.66.0.20,10.66.0.249,255.255.255.0,12h", "--dhcp-leasefile=" + leases, *flags],
                              stderr=subprocess.DEVNULL)
    children.append(server)
    time.sleep(.5)
    point = subprocess.Popen(["nsenter", "-t", str(ap.pid), "-n", sys.executable, __file__, "ap"], stdout=subprocess.PIPE)
    children.append(point)
    assert point.stdout.readline() == b"ready\n"
    time.sleep(EVERY + WAIT + .5)
    answers, known = {}, {}
    start = following = time.monotonic()
    while time.monotonic() < start + 12:
        if time.monotonic() >= following:
            join(air, {}, {})
            join(behind, answers, known)
            following += 1.5
        got = hear(behind, min(following, start + 12))
        if got and got[0] == 2 and got[1] in answers:
            answers[got[1]].append((got[3], time.monotonic() - known[got[1]]))
    for p in (point, server):
        p.terminate()
        p.wait(timeout=10)
    return [one[0] if one else None for one in list(answers.values())[:-1]]


try:
    # A machine with Docker sends bridged packets through its firewall as well.
    for one in Path("/proc/sys/net/bridge").glob("bridge-nf-call-*"):
        one.write_text("0")
    ap = subprocess.Popen(["unshare", "--net", "sh", "-c", "echo ready; exec sleep 300"], stdout=subprocess.PIPE)
    children.append(ap)
    assert ap.stdout.readline() == b"ready\n"
    ip("link add dev br-customer address 02:00:00:00:00:01 type bridge")
    ip("addr add 10.66.0.1/24 dev br-customer")
    ip("link set dev br-customer up")
    ip("link add dev wlan0 type veth peer name air")
    ip(f"link add dev lan1 type veth peer name wan netns {ap.pid}")
    ip("link add dev apbr address 02:00:00:00:00:59 type bridge", ap)
    ip(f"link add dev behind type veth peer name wifi netns {ap.pid}")
    for port in ("wlan0", "lan1"):
        ip(f"link set dev {port} master br-customer up")
    for port in ("wan", "wifi"):
        ip(f"link set dev {port} master apbr up", ap)
    ip("link set dev apbr up", ap)
    for port in ("air", "behind"):
        ip(f"link set dev {port} up")
    air, behind = plug("air"), plug("behind")
    time.sleep(1.5)
    late, soon = day(), day("--no-ping")
    # The fault: phones behind the access point get its address, or wait for seconds.
    assert any(one and one[0] == WRONG for one in late), late
    assert soon and all(one and one[0] == "10.66.0.1" and one[1] < .5 for one in soon), soon
    print("PASS access point with a DHCP server for emergencies: with answers at once it stays off, "
          f"before {sum(one is None or one[0] == WRONG for one in late)} of {len(late)} phones behind it got none or a wrong address")
finally:
    for p in children:
        if p.poll() is None:
            p.kill()
