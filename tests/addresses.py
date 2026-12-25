"""Devices that do not notice a restart of the router, and the real dnsmasq.

A device behind an access point keeps its address for hours without asking.
Meanwhile the restarted router must not give that address to another device.
Runs as root in an empty network namespace that acts as the router, with the
program and the start script of the package.
"""
import os
from pathlib import Path
import random
import select
import signal
import socket
import struct
import subprocess
import sys
import time

tmp, dnsmasq = Path(sys.argv[1]), sys.argv[2]
if socket.if_nameindex() != [(1, "lo")] or os.readlink("/proc/self/ns/net") == sys.argv[3]:
    raise RuntimeError("Expected an empty disposable network namespace")
UID = GID = 41873
MANY, NEW = 40, 60
state, runtime, leases = tmp / "kept", tmp / "kept-run", tmp / "restart.leases"
children = []


def total(data):
    n = sum(int.from_bytes(data[i:i + 2], "big") for i in range(0, len(data), 2))
    n = (n >> 16) + (n & 0xffff)
    return 0xffff - (n + (n >> 16)) % 0x10000


def ask(mac, xid, kind, more=b""):
    text = (bytes([1, 1, 6, 0]) + xid + bytes([0, 0, 128, 0]) + bytes(16) + mac + bytes(202) +
            bytes([99, 130, 83, 99, 53, 1, kind]) + more + b"\xff").ljust(300, b"\0")
    head = struct.pack("!BBHIBBH4s4s", 69, 0, 28 + len(text), 0, 64, 17, 0, bytes(4), b"\xff" * 4)
    head = head[:10] + total(head).to_bytes(2, "big") + head[12:]
    return b"\xff" * 6 + mac + b"\x08\0" + head + struct.pack("!HHHH", 68, 67, 8 + len(text), 0) + text


def answer(xid):
    """The kind of the answer and the address in it."""
    end = time.monotonic() + 5
    while select.select([air], [], [], max(0, end - time.monotonic()))[0]:
        r, where = air.recvfrom(2048)
        if where[2] != socket.PACKET_OUTGOING and len(r) > 285 and r[12:14] == b"\x08\0" and r[23] == 17 and r[36:38] == b"\0D" and r[46:50] == xid:
            return r[284], socket.inet_ntoa(r[58:62])
    raise AssertionError("no answer")


def join(mac):
    xid = os.urandom(4)
    air.send(ask(mac, xid, 1))
    kind, address = answer(xid)
    assert kind == 2
    air.send(ask(mac, xid, 3, b"\x32\x04" + socket.inet_aton(address) + b"\x36\x04" + socket.inet_aton("10.66.0.1")))
    assert answer(xid) == (5, address)
    return address


def boot():
    """What procd runs before dnsmasq, on an empty /tmp."""
    leases.unlink(missing_ok=True)
    script = Path("openwrt/kahaf-admin/files/kahaf-addresses.init").read_text()
    script = script.replace("/tmp/dhcp.leases", str(leases)).replace("/etc/kahaf/state", str(state))
    subprocess.run(["sh", "-euc", "config_load() { :; }\nconfig_get_bool() { eval \"$1=1\"; }\n" + script + "\nboot"], check=True, timeout=10)


def serve(*devices):
    """One life of the router: who gets which address?"""
    server = subprocess.Popen([dnsmasq, "-k", "-C", "/dev/null", "--port=0", "--user=root", "--pid-file=", "--dhcp-authoritative", "--interface=br-customer",
                               "--bind-dynamic", "--dhcp-range=10.66.0.20,10.66.0.249,255.255.255.0,12h", "--dhcp-leasefile=" + str(leases), "--no-ping"],
                              stderr=subprocess.DEVNULL)
    children.append(server)
    time.sleep(.5)
    program = subprocess.Popen([tmp / "ports-release", "br-customer", state, runtime, "block", leases])
    children.append(program)
    given = {mac: join(mac) for mac in devices}
    # A clean restart. dnsmasq has the list on disk before it answers.
    program.send_signal(signal.SIGTERM)
    assert program.wait(timeout=10) == 0
    server.terminate()
    server.wait(timeout=10)
    return given


try:
    for one in Path("/proc/sys/net/bridge").glob("bridge-nf-call-*"):
        one.write_text("0")
    for directory in (state, runtime):
        directory.mkdir(mode=0o700)
        os.chown(directory, UID, GID)
    for line in ("link set lo up", "link add dev br-customer address 02:00:00:00:00:01 type bridge", "addr add 10.66.0.1/24 dev br-customer",
                 "link set dev br-customer up", "link add dev wlan0 type veth peer name air", "link set dev wlan0 master br-customer up",
                 "link set dev air up"):
        subprocess.run(["ip", *line.split()], check=True, timeout=10)
    air = socket.socket(socket.AF_PACKET, socket.SOCK_RAW, socket.htons(3))
    air.bind(("air", 0))
    time.sleep(1.5)
    # Always the same devices, so always the same addresses.
    devices = [b"\x50\xc7\xbf\0" + (i * 37 + 5).to_bytes(2, "big") for i in range(MANY)]
    guests = [b"\x50\xc7\xbf\1" + i.to_bytes(2, "big") for i in range(NEW)]
    boot()
    assert not leases.exists()
    before = serve(*devices)
    assert len(set(before.values())) == MANY
    order = devices[:]
    random.Random(1).shuffle(order)
    quiet, back = order[:MANY // 2], order[MANY // 2:]
    used = {before[mac] for mac in quiet}

    # The fault: the list is gone, and somebody gets an address that is in use.
    kept = (state / "addresses").read_bytes()
    assert kept.count(b"\n") == MANY and (state / "addresses").stat().st_uid == UID
    (state / "addresses").unlink()
    boot()
    twice = sum(address in used for address in serve(*back, *guests).values())
    assert twice

    (state / "addresses").write_bytes(kept)
    boot()
    after = serve(*back, *guests)
    assert not used & set(after.values()) and all(after[mac] == before[mac] for mac in back)
    print(f"PASS restart of the router: {MANY} devices keep their addresses, before {twice} of {len(after)} got one that another device still used")
finally:
    for p in children:
        if p.poll() is None:
            p.kill()
