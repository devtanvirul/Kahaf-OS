"""Four private TAP segments. No host routing, disks or external interfaces."""
import ctypes
import fcntl
import os
import socket
import struct
import subprocess
from contextlib import closing, contextmanager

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


def segment(n):
    if libc.unshare(NET):
        raise OSError(ctypes.get_errno(), "unshare")
    peers[n] = os.open("/proc/self/ns/net", os.O_RDONLY)
    fd = os.open("/dev/net/tun", os.O_RDWR)
    taps.append(fd)
    # Linux TUNSETIFF, IFF_TAP | IFF_NO_PI
    fcntl.ioctl(fd, 0x400454ca, struct.pack("16sH22x", b"tap0", 0x1002))
    ip("link", "set", "tap0", "address", f"02:00:00:00:00:0{n}")
    ip("link", "set", "tap0", "up")
    ip("addr", "add", f"10.90.{n}.2/24", "dev", "tap0")
    ip("-6", "addr", "add", f"fd90:{n}::2/64", "dev", "tap0", "nodad")
    ip("route", "add", "default", "via", f"10.90.{n}.1", "dev", "tap0")
    ip("-6", "route", "add", "default", "via", f"fd90:{n}::1", "dev", "tap0")
    os.setns(router, NET)
    cmd.extend(["-netdev", f"tap,id=n{n},fd={fd}", "-device",
                f"virtio-net-pci,netdev=n{n},romfile=,mac=52:54:00:00:00:0{n}"])


def endpoint(n, family):
    os.setns(peers[n], NET)
    try:
        sock = socket.socket(family)
        sock.settimeout(4)
        return sock
    finally:
        os.setns(router, NET)


@contextmanager
def pair(n, family):
    with endpoint(9, family) as server, endpoint(n, family) as client:
        server.bind(("10.90.9.2" if family == socket.AF_INET else "fd90:9::2", 0))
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


def new_denied(n, family):
    with endpoint(9, family) as server, endpoint(n, family) as client:
        server.bind(("10.90.9.2" if family == socket.AF_INET else "fd90:9::2", 0))
        server.listen()
        client.settimeout(0.6)
        try:
            client.connect(server.getsockname())
        except TimeoutError:
            return
        raise AssertionError("new connection accepted")


def run(vm):
    def ready(stage):
        for raw in vm.stdout:
            line = raw.decode(errors="replace").strip()
            print(line)
            if line == "POLICY_READY " + stage:
                return
            if "Kernel panic" in line:
                break
        raise RuntimeError("guest did not reach " + stage)

    def ack(stage):
        vm.stdin.write((stage + "\n").encode())
        vm.stdin.flush()
        print("PASS dual-stack TCP", stage)

    ready("baseline")
    families = (socket.AF_INET, socket.AF_INET6)
    for af in families:
        for n in (3, 4, 7):
            with pair(n, af) as test:
                check(test, True)
    ack("baseline")
    ready("initial")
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


for number in (3, 4, 7, 9):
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
