"""Private TAP segments and an optional shared bridge. No host routing, disks or external interfaces."""
import ctypes
import json
import fcntl
import os
import socket
import struct
import sys
import time
import threading
import subprocess
from contextlib import ExitStack, closing, contextmanager

cold = sys.argv[1:] == ["cold"]
turnover = sys.argv[1:] == ["turnover"]
handover = sys.argv[1:] == ["handover"]
shared = handover or turnover or cold or sys.argv[1:] == ["shared"]
NET = 0x40000000
libc = ctypes.CDLL(None, use_errno=True)
router = os.open("/proc/self/ns/net", os.O_RDONLY)
assert os.fstat(router).st_ino != os.stat("/proc/1/ns/net").st_ino
assert socket.if_nameindex() == [(1, "lo")]
uid, gid = int(os.environ["SUDO_UID"]), int(os.environ["SUDO_GID"])
assert uid and gid
peers = {}
taps = []
cmd = ["qemu-system-aarch64", "-machine", "virt", "-cpu", "cortex-a53",
       "-m", "256M", "-display", "none", "-serial", "stdio", "-monitor",
       "none", "-no-reboot", "-kernel", "generic-kernel.bin", "-initrd",
       "ramdisk", "-append", "console=ttyAMA0 rdinit=/policy-init kahaf_policy=1 panic=1 quiet"]


def ip(*args):
    subprocess.run(["ip", *args], check=True)


def tap(n):
    fd = os.open("/dev/net/tun", os.O_RDWR)
    taps.append(fd)
    # Linux TUNSETIFF, IFF_TAP | IFF_NO_PI
    fcntl.ioctl(fd, 0x400454ca, struct.pack("16sH22x", b"tap0", 0x1002))
    cmd.extend(["-netdev", f"tap,id=n{n},fd={fd}", "-device",
                f"virtio-net-pci,netdev=n{n},romfile=,mac=52:54:00:00:00:0{n}"])


def segment(n):
    if libc.unshare(NET):
        raise OSError(ctypes.get_errno(), "unshare")
    peers[n] = os.open("/proc/self/ns/net", os.O_RDONLY)
    tap(n)
    ip("link", "set", "tap0", "address", f"02:00:00:00:00:0{n}")
    ip("link", "set", "tap0", "up")
    ip("addr", "add", f"10.90.{n}.2/24", "dev", "tap0")
    ip("-6", "addr", "add", f"fd90:{n}::2/64", "dev", "tap0", "nodad")
    ip("route", "add", "default", "via", f"10.90.{n}.1", "dev", "tap0")
    ip("-6", "route", "add", "default", "via", f"fd90:{n}::1", "dev", "tap0")
    os.setns(router, NET)


def customer_bridge():
    # The TAP and veth switch live only in the empty outer namespace.
    ip("link", "add", "ap0", "type", "bridge", "mcast_snooping", "0")
    ip("link", "set", "ap0", "up")
    tap(3)
    ip("link", "set", "tap0", "master", "ap0")
    ip("link", "set", "tap0", "up")
    for n in ((2, 3, 4, 6) if turnover else (3, 4, 6)):
        port = f"client{n}"
        ip("link", "add", port, "type", "veth", "peer", "name", "station")
        ip("link", "set", port, "master", "ap0")
        ip("link", "set", port, "up")
        # Keep one named namespace handle while moving the client endpoint.
        if libc.unshare(NET):
            raise OSError(ctypes.get_errno(), "unshare")
        peers[n] = os.open("/proc/self/ns/net", os.O_RDONLY)
        # A helper process in the destination namespace gives iproute2 a PID.
        with subprocess.Popen(["sleep", "30"]) as helper:
            try:
                os.setns(router, NET)
                ip("link", "set", "station", "netns", str(helper.pid))
            finally:
                helper.terminate()
        os.setns(peers[n], NET)
        ip("link", "set", "station", "address", f"02:00:00:00:00:0{n}")
        ip("link", "set", "station", "up")
        if turnover:
            with open("/proc/sys/net/ipv6/conf/station/use_tempaddr", "w") as setting:
                setting.write("2" if n == 3 else "0")
        lease("add", n)
        os.setns(router, NET)


def lease(action, addr):
    ip("addr", action, f"10.90.3.{addr}/24", "dev", "station")
    flags = ["nodad"] if action == "add" else []
    ip("-6", "addr", action, f"fd90:3::{addr}/64", "dev", "station", *flags)
    if action == "add":
        for af, gateway in (("-4", "10.90.3.1"), ("-6", "fd90:3::1")):
            ip(af, "route", "replace", "default", "via", gateway, "dev", "station")


def reassign(recipient=4):
    for n, action, addr in [(3, "del", 3), (recipient, "del", recipient), (3, "add", 13), (recipient, "add", 3)]:
        os.setns(peers[n], NET)
        lease(action, addr)
    # Prove local bidirectional reachability after neighbor cache turnover.
    # Otherwise an expired peer could appear blocked just because routing broke.
    for n in (3, recipient):
        os.setns(peers[n], NET)
        for gateway in ("10.90.3.1", "fd90:3::1"):
            for attempt in range(20):
                ping = subprocess.run(["ping", "-n", "-c", "1", "-W", "1", gateway],
                                      stdout=subprocess.DEVNULL, timeout=3)
                if ping.returncode == 0:
                    break
                if ping.returncode != 1:
                    ping.check_returncode()
            else:
                raise RuntimeError(f"peer {n} lost its route to {gateway}")
    os.setns(router, NET)


def udp_binding(stack, family):
    """Retain a real reply tuple while the original address changes owner."""
    server = stack.enter_context(endpoint(9, family, socket.SOCK_DGRAM))
    client = stack.enter_context(endpoint(3, family, socket.SOCK_DGRAM))
    server.bind(("10.90.9.2" if family == socket.AF_INET else "fd90:9::2", 0))
    client.connect(server.getsockname())
    server.connect(client.getsockname())
    check((client, server), True)
    return client, server


def shared_checks(ready, ack, families):
    moved = []
    flows = []
    with ExitStack() as stack:
        steady = [stack.enter_context(pair(n, af)) for n in (6, 7) for af in families]
        grace = [stack.enter_context(pair(4, af)) for af in families]
        for stage in ("initial", "cutoff", "renewed", "withdrawn", "reassigned"):
            if stage != "initial":
                ready(stage)
            for stream in steady:
                check(stream, True)
            for i, af in enumerate(families):
                if stage in ("initial", "cutoff"):
                    check(grace[i], stage == "initial")
                    new_denied(3, af)
                if stage != "initial":
                    new_denied(4, af)
                if stage == "renewed":
                    renewed = stack.enter_context(pair(3, af))
                    check(renewed, True)
                    moved.append(renewed)
                    flows.append(udp_binding(stack, af))
                if stage == "withdrawn":
                    check(moved[i], False)
                    check(flows[i], False)
                    new_denied(3, af)
                if stage == "reassigned":
                    # The expired station now owns the exact previous UDP
                    # address and port. Old replies must not follow it.
                    previous, server = flows[i]
                    address = previous.getsockname()
                    previous.close()
                    with endpoint(4, af, socket.SOCK_DGRAM) as reused:
                        reused.bind(address)
                        reused.connect(server.getsockname())
                        check((reused, server), False)
                    with pair(3, af) as restored:
                        expected = "10.90.3.13" if i == 0 else "fd90:3::13"
                        assert restored[0].getsockname()[0] == expected
                        check(restored, True)
            if stage == "withdrawn":
                reassign()
            if stage == "reassigned":
                print("PASS IPv4 and IPv6 UDP tuple reuse denied in both directions")
            ack(stage)
        ready("shared_pass")
        ack("shared_pass")


def dhcp_request(n, old):
    os.setns(peers[n], NET)
    try:
        ip("addr", "del", f"10.90.3.{old}/24", "dev", "station")
        client = subprocess.run(["udhcpc", "-i", "station", "-f", "-n", "-q", "-t", "4",
                                 "-T", "2", "-s", os.path.abspath("dhcp-hook")],
                                text=True, stdout=subprocess.PIPE, timeout=15, check=True)
        addresses = [line[6:] for line in client.stdout.splitlines() if line.startswith("LEASE=")]
        assert addresses == [f"10.90.3.{20+n}"], addresses
        ip("addr", "add", addresses[0] + "/24", "dev", "station")
        ip("route", "replace", "default", "via", "10.90.3.1", "dev", "station")
    finally:
        os.setns(router, NET)


DHCP_STAGES = ("dhcp", "bound", "duplicate_ip", "restored_duplicate_ip",
               "duplicate_mac", "restored_duplicate_mac", "short_lease", "timed_out",
               "malformed", "reconnect", "dhcp_pass")


def dhcp_checks(ready, ack):
    ready("dhcp")
    for n, old in ((3, 13), (4, 3), (6, 6)):
        dhcp_request(n, old)
    ack("dhcp")
    for stage in DHCP_STAGES[1:]:
        ready(stage)
        if stage == "reconnect":
            dhcp_request(3, 23)
        for n in (3, 4, 6, 7):
            denied = n == 4 or (stage == "malformed" and n != 7) or (
                stage in ("duplicate_ip", "duplicate_mac", "timed_out") and n == 3)
            if denied:
                new_denied(n, socket.AF_INET)
            else:
                with pair(n, socket.AF_INET) as stream:
                    check(stream, True)
        with pair(6, socket.AF_INET6) as independent:
            check(independent, True)
        ack(stage)


WATCH_STAGES = ("watch_acquire", "clock_wait", "watch_ready", "watch_lost",
                "watch_recovered", "wrong_identity", "retired_identity", "producer_down", "old_ignored", "watch_acquire_again",
                "producer_recovered", "clock_lost", "clock_recovered")


def ntp_peer(udp, stop, replies):
    # Private time reference in the upstream namespace. Only the guest can
    # reach this socket. Never set or adjust the runner clock.
    def stamp():
        return struct.pack("!Q", int((time.time()+2208988800)*(1 << 32)))

    while not stop.is_set():
        try:
            packet, addr = udp.recvfrom(512)
        except TimeoutError:
            continue
        if addr[0] != "10.90.9.1" or len(packet) < 48 or packet[0] & 7 != 3:
            continue
        received = stamp()
        header = struct.pack("!BBBbII4s", (packet[0] & 56) | 4, 1, 4, -20, 0, 1, b"LOCL")
        udp.sendto(header + received + packet[40:48] + received + stamp(), addr)
        replies.append(addr)


def sync_time(ready, ack):
    stop = threading.Event()
    replies = []
    with endpoint(9, socket.AF_INET, socket.SOCK_DGRAM) as udp:
        udp.bind(("10.90.9.2", 123))
        udp.settimeout(0.2)
        thread = threading.Thread(target=ntp_peer, args=(udp, stop, replies))
        thread.start()
        try:
            ack("clock_wait")
            ready("ntp_verified")
        finally:
            stop.set()
            thread.join()
    assert replies
    print("PASS isolated NTP responses", len(replies))
    ack("ntp_verified")


def watch_checks(ready, ack):
    with pair(7, socket.AF_INET) as personal, pair(6, socket.AF_INET6) as v6:
        for stage in WATCH_STAGES:
            ready(stage)
            if stage in ("watch_acquire", "watch_acquire_again"):
                for n in (3, 4, 6):
                    dhcp_request(n, 20+n)
            else:
                allowed = stage in ("watch_ready", "watch_recovered",
                                    "producer_recovered", "clock_recovered")
                for n in (3, 6, 4):
                    if allowed and n != 4:
                        with pair(n, socket.AF_INET) as stream:
                            check(stream, True)
                    else:
                        new_denied(n, socket.AF_INET)
            check(personal, True)
            check(v6, True)
            if stage == "clock_wait":
                sync_time(ready, ack)
            else:
                ack(stage)


def endpoint(n, family, kind=socket.SOCK_STREAM):
    os.setns(peers[n], NET)
    try:
        sock = socket.socket(family, kind)
        sock.settimeout(4)
        return sock
    finally:
        os.setns(router, NET)


@contextmanager
def pair(n, family, source=None):
    with endpoint(9, family) as server, endpoint(n, family) as client:
        server.bind(("10.90.9.2" if family == socket.AF_INET else "fd90:9::2", 0))
        if source:
            client.bind((source, 0))
        server.listen()
        client.connect(server.getsockname())
        with closing(server.accept()[0]) as remote:
            remote.settimeout(4)
            yield client, remote


def check(stream, allowed):
    a, b = stream
    for src, dst in ((a, b), (b, a)):
        src.sendall(b"x")
        dst.settimeout(4 if allowed else 0.6)
        try:
            received = dst.recv(1)
        except TimeoutError:
            if allowed:
                raise
        else:
            assert allowed and received == b"x", "unexpected data or EOF"


def new_denied(n, family, source=None):
    with endpoint(9, family) as server, endpoint(n, family) as client:
        server.bind(("10.90.9.2" if family == socket.AF_INET else "fd90:9::2", 0))
        if source:
            client.bind((source, 0))
        server.listen()
        client.settimeout(0.6)
        try:
            client.connect(server.getsockname())
        except TimeoutError:
            return
        raise AssertionError("new connection accepted")


def upstream_ra():
    # Isolated TAP only. Advertise a second on-link prefix, no default route.
    os.setns(peers[9], NET)
    try:
        ip("-6", "addr", "add", "fd91:9::2/64", "dev", "tap0", "nodad")
        index = socket.if_nametoindex("tap0")
        with socket.socket(socket.AF_INET6, socket.SOCK_RAW, socket.IPPROTO_ICMPV6) as sock:
            sock.setsockopt(socket.IPPROTO_IPV6, socket.IPV6_MULTICAST_HOPS, 255)
            header = struct.pack("!BBHBBHII", 134, 0, 0, 64, 0, 0, 0, 0)
            prefix = socket.inet_pton(socket.AF_INET6, "fd91:9::")
            option = struct.pack("!BBBBIII16s", 3, 4, 64, 0xc0, 300, 180, 0, prefix)
            for _ in range(2):
                sock.sendto(header + option, ("ff02::1", 0, 0, index))
                time.sleep(.3)
    finally:
        os.setns(router, NET)


def station_inventory():
    # One private veth per station provides identity independently of the IID.
    with socket.socket(socket.AF_INET6, socket.SOCK_RAW, socket.IPPROTO_ICMPV6) as sock:
        index = socket.if_nametoindex("ap0")
        sock.setsockopt(socket.IPPROTO_IPV6, socket.IPV6_MULTICAST_HOPS, 255)
        header = struct.pack("!BBHBBHII", 134, 0, 0, 64, 0, 0, 0, 0)
        prefix = socket.inet_pton(socket.AF_INET6, "fd90:3::")
        option = struct.pack("!BBBBIII16s", 3, 4, 64, 0xc0, 7200, 3600, 0, prefix)
        for _ in range(3):
            sock.sendto(header + option, ("ff02::1", 0, 0, index))
            time.sleep(.4)
    records = {}
    for n in (2, 3, 4, 6):
        os.setns(peers[n], NET)
        try:
            for _ in range(40):
                data = json.loads(subprocess.check_output(
                    ["ip", "-j", "-6", "addr", "show", "dev", "station"]))[0]
                device = json.loads(subprocess.check_output(["ip", "-j", "link", "show", "station"]))[0]
                assert device["address"] == f"02:00:00:00:00:0{n}"
                found = {}
                for row in data["addr_info"]:
                    src = row["local"]
                    if (src.startswith("fd90:3:") and not row.get("tentative")
                            and not row.get("dadfailed") and 120 < row["valid_life_time"] <= 7200):
                        found[bool(row.get("temporary"))] = (n, src, int(time.time()) + row["valid_life_time"])
                if False in found and (n != 3 or True in found):
                    break
                time.sleep(.25)
            else:
                raise AssertionError(data)
            records[n] = found[False]
            if n == 3:
                records["new"] = found[True]
            for _, src, _ in found.values():
                subprocess.run(["ping", "-6", "-I", src, "-n", "-c", "1", "-W", "2",
                                "fd90:3::1"], check=True, timeout=4)
        finally:
            os.setns(router, NET)
    assert len({r[1] for r in records.values()}) == 5
    print("PASS four station SLAAC inventory", records)
    return records


def turnover_checks(vm, ready, ack):
    af = socket.AF_INET6
    ready("inventory_fresh")
    records = station_inventory()
    old, new = records[3][1], records["new"][1]
    with ExitStack() as stack:
        personal = [stack.enter_context(pair(7, family)) for family in (socket.AF_INET, af)]
        for stage in ("fresh", "conflict", "rotated", "short", "elapsed"):
            if stage != "elapsed":
                if stage != "fresh":
                    ready("inventory_" + stage)
                rows = [records[i] for i in (2, 4, 6)]
                if stage in ("fresh", "conflict"):
                    rows.append(records[3])
                if stage == "conflict":
                    # A second claim from an expired subscriber must still veto the old grant.
                    rows.append((4, old, records[3][2]))
                if stage in ("conflict", "rotated"):
                    rows.append(records["new"])
                if stage == "short":
                    rows.append((3, new, int(time.time()) + 8))
                for n, address, expiry in rows:
                    vm.stdin.write(f"{n} {address} {expiry}\n".encode())
                vm.stdin.write(b"end\n")
                vm.stdin.flush()
            ready("v6_" + stage)
            if stage == "fresh":
                free = stack.enter_context(pair(6, af, records[6][1]))
                first = stack.enter_context(pair(3, af, old))
                check(first, True)
                new_denied(3, af, new)
            if stage == "conflict":
                check(first, False)
                replacement = stack.enter_context(pair(3, af, new))
            if stage != "fresh":
                check(replacement, stage != "elapsed")
                new_denied(3, af, old)
                if stage == "elapsed":
                    new_denied(3, af, new)
                else:
                    with pair(3, af, new) as live:
                        check(live, True)
            for n in (2, 4):
                new_denied(n, af, records[n][1])
            for flow in [free, *personal]:
                check(flow, True)
            ack("v6_" + stage)
    ready("done")


def metered_datagrams(n, af):
    up, down = (100, 200) if n == 3 else (300, 400)
    with endpoint(9, af, socket.SOCK_DGRAM) as server, endpoint(n, af, socket.SOCK_DGRAM) as client:
        server.bind(("10.90.9.2" if af == socket.AF_INET else "fd90:9::2", 0))
        client.connect(server.getsockname())
        server.connect(client.getsockname())
        client.sendall(b"u" * up)
        assert server.recv(1024) == b"u" * up
        server.sendall(b"d" * down)
        assert client.recv(1024) == b"d" * down
    # Counter units include one IP and one UDP header per datagram.
    headers = 28 if af == socket.AF_INET else 48
    return up + headers, down + headers


def handover_checks(ready, ack, measured):
    families = (socket.AF_INET, socket.AF_INET6)
    with ExitStack() as stack:
        ready("mark_conflict")
        for af in families:
            new_denied(3, af)
            with pair(7, af) as unaffected:
                check(unaffected, True)
        ack("mark_conflict")
        ready("measure")
        expected = {}
        for n, customer in ((3, 2), (6, 5)):
            readings = [metered_datagrams(n, af) for af in families]
            expected[customer] = tuple(map(sum, zip(*readings)))
        for af in families:
            new_denied(4, af)
            metered_datagrams(7, af)
        ack("measure")
        ready("owner_first")
        assert measured == expected, (measured, expected)
        print("PASS exact customer byte deltas", measured)
        personal = [stack.enter_context(pair(7, af)) for af in families]
        # Loss probes leave unacknowledged data on both send queues. Keep
        # independent established sockets idle until the address changes owner.
        loss_tcp = [stack.enter_context(pair(3, af)) for af in families]
        old_tcp = [stack.enter_context(pair(3, af)) for af in families]
        old_udp = [udp_binding(stack, af) for af in families]
        for flow in personal + loss_tcp:
            check(flow, True)
        for client, remote in old_tcp:
            # End with client data so the upstream reply is acknowledged.
            check((remote, client), True)
        for af in families:
            with pair(6, af) as other:
                check(other, True)
        ack("owner_first")
        ready("owner_lost")
        for flow in loss_tcp:
            check(flow, False)
        for flow in personal:
            check(flow, True)
        ack("owner_lost")
        ready("owner_gap")
        for af in families:
            new_denied(3, af)
            new_denied(6, af)
        for flow in personal:
            check(flow, True)
        # Release the old owner only after the guest has withdrawn the grants.
        reassign(6)
        ack("owner_gap")
        ready("owner_second")
        for af, tcp, udp in zip(families, old_tcp, old_udp):
            # Confirm both stations are online on their new addresses first.
            for n in (3, 6):
                with pair(n, af) as fresh:
                    check(fresh, True)
            client, remote = udp
            address = client.getsockname()
            client.close()
            with endpoint(6, af, socket.SOCK_DGRAM) as reused:
                reused.bind(address)
                reused.connect(remote.getsockname())
                # Send an old reply before the new owner has sent any UDP data.
                check((remote, reused), False)
                tcp[1].sendall(b"old")
                # A different upstream port must work from this same address.
                with endpoint(9, af, socket.SOCK_DGRAM) as fresh:
                    fresh.bind((remote.getsockname()[0], 0))
                    reused.connect(fresh.getsockname())
                    fresh.connect(reused.getsockname())
                    check((reused, fresh), True)
            print("PASS active-to-active handover", af.name)
        for flow in personal:
            check(flow, True)
        ack("owner_second")
        ready("udp_idle")
        for af, (_, remote) in zip(families, old_udp):
            with endpoint(6, af, socket.SOCK_DGRAM) as same:
                same.bind(remote.getpeername())
                same.connect(remote.getsockname())
                remote.sendall(b"unsolicited")
                same.settimeout(.7)
                try:
                    same.recv(32)
                except TimeoutError:
                    pass
                else:
                    raise AssertionError("unsolicited reply after UDP expiry")
                check((same, remote), True)
                print("PASS identical UDP tuple after idle", af.name)
        for flow in personal:
            check(flow, True)
        ack("udp_idle")
        ready("done")


def run(vm):
    measured = {}

    def ready(stage):
        offsets = {}
        for raw in vm.stdout:
            line = raw.decode(errors="replace").strip()
            print(line)
            if line.startswith("USAGE "):
                customer, up, down = map(int, line.split()[1:])
                assert stage == "owner_first" and customer not in measured
                measured[customer] = (up, down)
            if line.startswith(("GUEST_BEFORE ", "GUEST_AFTER ")):
                key, epoch = line.split()
                offsets[key] = time.time() - int(epoch)
            if line == "POLICY_READY " + stage:
                if stage == "ntp_verified":
                    assert offsets["GUEST_BEFORE"] > 20 and abs(offsets["GUEST_AFTER"]) < 3, offsets
                    print("PASS guest clock offsets", offsets)
                return
            if "Kernel panic" in line:
                break
        raise RuntimeError("guest did not reach " + stage)

    def ack(stage):
        vm.stdin.write((stage + "\n").encode())
        vm.stdin.flush()
        label = "DHCPv4" if stage in DHCP_STAGES + WATCH_STAGES else "dual-stack TCP"
        print("PASS", "NTP" if stage == "ntp_verified" else label, stage)

    if handover:
        handover_checks(ready, ack, measured)
        return
    if turnover:
        turnover_checks(vm, ready, ack)
        return
    if cold:
        for stage in ("boot_replay", "boot_retired", "boot_empty", "boot_bound"):
            ready(stage)
            for af in (socket.AF_INET, socket.AF_INET6):
                with pair(7, af) as personal:
                    check(personal, True)
            for n in (3, 4, 6):
                if stage == "boot_bound" and n != 4:
                    with pair(n, socket.AF_INET) as client:
                        check(client, True)
                else:
                    new_denied(n, socket.AF_INET)
                new_denied(n, socket.AF_INET6)
            if stage == "boot_empty":
                for n in (3, 4, 6):
                    dhcp_request(n, 20+n)
            ack(stage)
        ready("upstream_ra")
        upstream_ra()
        ack("upstream_ra")
        ready("upstream_slaac")
        os.setns(peers[9], NET)
        try:
            target = "fd91:9::5054:ff:fe00:9"
            subprocess.run(["ping", "-6", "-I", "fd91:9::2", "-c", "2", "-W", "2", target],
                           check=True, timeout=8)
            neighbor = subprocess.check_output(["ip", "-6", "neigh", "show", "to", target,
                                                "dev", "tap0"], text=True)
            assert "lladdr 52:54:00:00:00:09" in neighbor, neighbor
            print("PASS guest upstream SLAAC", neighbor)
        finally:
            os.setns(router, NET)
        ack("upstream_slaac")
        ready("done")
        return
    ready("baseline")
    families = (socket.AF_INET, socket.AF_INET6)
    for af in families:
        for n in ((3, 4, 6, 7) if shared else (3, 4, 7)):
            with pair(n, af) as test:
                check(test, True)
    ack("baseline")
    ready("initial")
    if shared:
        shared_checks(ready, ack, families)
        dhcp_checks(ready, ack)
        watch_checks(ready, ack)
        ready("done")
        return
    with pair(4, families[0]) as v4, pair(4, families[1]) as v6, \
            pair(7, families[0]) as p4, pair(7, families[1]) as p6:
        for stage in ("initial", "reload", "cutoff", "revoked", "restarted", "renewed"):
            if stage != "initial":
                ready(stage)
            for personal in (p4, p6):
                check(personal, True)
            for af, customer in zip(families, (v4, v6)):
                active = stage in ("initial", "reload")
                check(customer, active)
                if not active:
                    new_denied(4, af)
                if stage == "renewed":
                    with pair(3, af) as restored:
                        check(restored, True)
                else:
                    new_denied(3, af)
            ack(stage)
    ready("done")


if shared:
    cmd[-1] += " kahaf_shared=1"
    if cold:
        cmd[cmd.index("ramdisk")] = "coldram"
        cmd[-1] += " kahaf_cold=1"
    if turnover:
        cmd[-1] += " kahaf_turnover=1"
    if handover:
        cmd[-1] += " kahaf_handover=1"
    customer_bridge()
    if cold:
        for n in (3, 4, 6):
            os.setns(peers[n], NET)
            ip("addr", "del", f"10.90.3.{n}/24", "dev", "station")
            ip("addr", "add", f"10.90.3.{20+n}/24", "dev", "station")
            ip("route", "replace", "default", "via", "10.90.3.1", "dev", "station")
        os.setns(router, NET)
for number in ((7, 9) if shared else (3, 4, 7, 9)):
    segment(number)
with subprocess.Popen(cmd, pass_fds=taps, user=uid, group=gid, extra_groups=[],
                      stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                      stderr=subprocess.STDOUT) as guest:
    try:
        run(guest)
        assert guest.wait(timeout=10) == 0
    finally:
        if guest.poll() is None:
            guest.kill()
