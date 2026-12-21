"""Run only in the disposable root network and PID namespaces from live6.sh."""
import contextlib
import fcntl
import struct
import signal
import ipaddress
import json
import os
import re
import socket
import subprocess
import sys
import time
from pathlib import Path

assert os.getpid() == 1 and socket.if_nameindex() == [(1, "lo")]
signal.alarm(140)
prefix = ipaddress.IPv6Network("fd90:3::/64")


def run(*cmd):
    return subprocess.check_output(cmd, text=True, timeout=8)


@contextlib.contextmanager
def process(*args):
    proc = subprocess.Popen(args)
    try:
        yield proc
    finally:
        proc.terminate()
        try:
            proc.wait(timeout=3)
        except subprocess.TimeoutExpired:
            proc.kill()
            proc.wait()


def wait_for(query, proc):
    for _ in range(80):
        result = query()
        if result:
            return result
        if proc.poll() is not None:
            raise RuntimeError(f"{proc.args[0]} stopped early")
        time.sleep(.25)
    raise RuntimeError(f"timeout waiting for {query.__name__}")


# Keep dhclient on its standard permitted paths inside private mounts.
assert Path("/var/lib/dhcp").is_dir()
for directory in ("/var/lib/dhcp", "/run"):
    run("mount", "-t", "tmpfs", "-o", "size=2m,nosuid,nodev", "tmpfs", directory)


def station(stack, n):
    port = f"port{n}"
    mac = f"02:00:00:00:00:0{n}"
    peer = stack.enter_context(process("unshare", "--net", "--", "sleep", "150"))
    for _ in range(100):
        if os.stat(f"/proc/{peer.pid}/ns/net").st_ino != os.stat("/proc/self/ns/net").st_ino:
            break
        time.sleep(.02)
    else:
        raise RuntimeError("missing private station")
    ns = ["nsenter", "-t", str(peer.pid), "-n", "--"]
    run("ip", "link", "add", port, "type", "veth", "peer", "name", "sta6")
    run("ip", "link", "set", port, "master", "lab6")
    run("ip", "link", "set", port, "up")
    run("ip", "link", "set", "sta6", "netns", str(peer.pid))
    run(*ns, "ip", "link", "set", "lo", "up")
    run(*ns, "ip", "link", "set", "sta6", "address", mac)
    run(*ns, "ip", "link", "set", "sta6", "up")
    assert json.loads(run(*ns, "ip", "-j", "link", "show", "sta6"))[0]["address"] == mac
    return ns, mac


def observe(stack, server, n, ns, mac):
    leasefile = Path(f"/var/lib/dhcp/dhclient6-{n}.leases")
    def slaac():
        info = json.loads(run(*ns, "ip", "-j", "-6", "addr", "show", "dev", "sta6"))
        for row in info[0]["addr_info"]:
            address = ipaddress.IPv6Address(row["local"])
            if address in prefix and not row.get("tentative") and not row.get("dadfailed"):
                assert 0 < row["valid_life_time"] < 4294967295
                return address, int(time.time()) + row["valid_life_time"]

    auto, lifetime = wait_for(slaac, server)
    print("SLAAC from router advertisement", auto)
    client = stack.enter_context(process(*ns, "dhclient", "-6", "-1", "-d", "-v",
                                         "-sf", "/bin/true", "-cf", "/dev/null",
                                         "-lf", str(leasefile),
                                         "-pf", f"/run/dhclient6-{n}.pid", "sta6"))

    def assigned():
        if not leasefile.exists() or not Path("server").exists():
            return None
        addresses = re.findall(r"\biaaddr\s+([0-9a-fA-F:]+)", leasefile.read_text())
        for row in Path("server").read_text().splitlines():
            fields = row.split()
            if len(fields) != 5 or not fields[0].isdigit():
                continue
            address = ipaddress.IPv6Address(fields[2])
            if address in prefix and address in map(ipaddress.IPv6Address, addresses):
                assert fields[1].isdigit() and fields[4] != "*"
                return address, int(fields[0]), fields[4]

    address, expiry, duid = wait_for(assigned, client)
    print("DHCPv6 client and server lease match", address)
    # The client hook is disabled so neither DNS nor host configuration changes.
    run(*ns, "ip", "-6", "addr", "add", f"{address}/128", "dev", "sta6", "nodad")
    for src in (auto, address):
        run(*ns, "ping", "-6", "-I", str(src), "-c", "1", "-W", "3", "fd90:3::1")
        rows = json.loads(run("ip", "-j", "-6", "neigh", "show", "dev", "lab6"))
        assert any(r["dst"] == str(src) and r.get("lladdr") == mac for r in rows), rows
    subprocess.run([sys.argv[1], str(address), str(expiry), str(auto), str(lifetime), str(n)], check=True)

    return ns, address, expiry, auto, lifetime, duid


with contextlib.ExitStack() as stack:
    run("ip", "link", "add", "lab6", "type", "bridge", "mcast_snooping", "0")
    run("ip", "link", "set", "lab6", "address", "02:00:00:00:01:01")
    run("ip", "link", "set", "lo", "up")
    run("ip", "link", "set", "lab6", "up")
    run("ip", "-6", "addr", "add", "fd90:3::1/64", "dev", "lab6", "nodad")
    stations = {n: station(stack, n) for n in (3, 4)}
    time.sleep(3)
    server = stack.enter_context(process(
        "dnsmasq", "--no-daemon", "--conf-file=/dev/null", "--port=0",
        "--interface=lab6", "--bind-interfaces", "--enable-ra", "--ra-param=lab6,5,60",
        "--dhcp-range=fd90:3::20,fd90:3::40,slaac,64,10m",
        "--dhcp-leasefile=" + str(Path("server").resolve())))

    records = [observe(stack, server, n, *stations[n]) for n in stations]
    assert len({row[5] for row in records}) == 2
    assert len({addr for row in records for addr in (row[1], row[3])}) == 4
    leases = Path("server").read_text().splitlines()
    for _, address, expiry, _, _, duid in records:
        assert any(len(f) == 5 and f[4] == duid and f[2] == str(address)
                   and int(f[0]) == expiry > time.time() for f in map(str.split, leases))
    print("PASS two distinct DHCPv6 clients with concurrent leases")

    # Let a separate OpenWrt kernel observe the two downstream stations.
    uid, gid = int(os.environ["SUDO_UID"]), int(os.environ["SUDO_GID"])
    assert uid and gid
    tap = stack.enter_context(open("/dev/net/tun", "r+b", buffering=0))
    fd = tap.fileno()
    fcntl.ioctl(fd, 0x400454ca, struct.pack("16sH22x", b"guest6", 0x1002))
    run("ip", "link", "set", "guest6", "master", "lab6")
    run("ip", "link", "set", "guest6", "up")
    cmd = ["qemu-system-aarch64", "-machine", "virt", "-cpu", "cortex-a53", "-m", "256M",
           "-display", "none", "-serial", "stdio", "-monitor", "none", "-no-reboot",
           "-kernel", "generic-kernel.bin", "-initrd", "downram", "-append",
           "console=ttyAMA0 rdinit=/downstream-init kahaf_downstream=1 panic=1 quiet",
           "-netdev", f"tap,id=obs,fd={fd}", "-device",
           "virtio-net-pci,netdev=obs,romfile=,mac=52:54:00:00:00:08"]
    with subprocess.Popen(cmd, pass_fds=(fd,), user=uid, group=gid, extra_groups=[],
                          stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT) as vm:
        try:
            def expect(marker):
                for raw in vm.stdout:
                    line = raw.decode(errors="replace").strip()
                    print(line)
                    if line == marker:
                        return
                    if "Kernel panic" in line:
                        break
                raise RuntimeError(marker)

            expect("DOWNSTREAM_START")
            for ns, address, expiry, auto, lifetime, duid in records:
                vm.stdin.write(f"{address} {expiry} {auto} {lifetime}\n".encode())
            vm.stdin.flush()
            expect("DOWNSTREAM_READY")
            target = "fd90:3::100"
            for ns, address, _, auto, _, _ in records:
                for src in (address, auto):
                    run(*ns, "ping", "-6", "-I", str(src), "-c", "2", "-W", "2", target)
            run(*ns, "ip", "-6", "addr", "add", "fd90:3::bad/128", "dev", "sta6", "nodad")
            denied = subprocess.run([*ns, "ping", "-6", "-I", "fd90:3::bad",
                                     "-c", "1", "-W", "1", target], timeout=5)
            assert denied.returncode == 1
            vm.stdin.write(b"probes\n")
            vm.stdin.flush()
            expect("DOWNSTREAM_PASS")
            assert vm.wait(timeout=10) == 0
        finally:
            if vm.poll() is None:
                vm.kill()
