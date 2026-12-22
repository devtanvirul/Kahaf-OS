"""Hold both ends of real TCP connections across the lab's nft transactions."""
import os
import select
import socket
import sys
import time
from contextlib import ExitStack

assert sys.flags.isolated and not sys.flags.optimize
assert os.stat("/proc/1/ns/net").st_ino != os.stat("/proc/self/ns/net").st_ino
assert len(sys.argv)==10 and len(set(sys.argv[1:]))==9
assert {name for _,name in socket.if_nameindex()} == {
    "lo","personal","management","uplink",*(f"cust{i}" for i in range(1,7))}
router=os.open("/proc/self/ns/net",os.O_RDONLY)
families=(socket.AF_INET,socket.AF_INET6)


def endpoint(peer,family):
    # Sockets keep their namespace after this single-threaded process returns.
    if peer:
        pid=int(sys.argv[peer])
        fd=os.open(f"/proc/{pid}/ns/net",os.O_RDONLY)
        try:
            assert os.fstat(fd).st_ino not in (os.fstat(router).st_ino,os.stat("/proc/1/ns/net").st_ino)
            os.setns(fd,os.CLONE_NEWNET)
            assert {n for _,n in socket.if_nameindex()}=={"lo","endpoint"}
            sock=socket.socket(family,socket.SOCK_STREAM)
        finally:
            os.setns(router,os.CLONE_NEWNET)
            os.close(fd)
    else:
        sock=socket.socket(family,socket.SOCK_STREAM)
    sock.settimeout(3)
    return stack.enter_context(sock)


def address(family,network,last):
    return f"192.0.{network}.{last}" if family==socket.AF_INET else f"fd09:{network}::{last}"


def connect(peer,family,service=9,last=2):
    # Management and recovery listeners live on separate router addresses.
    listener=endpoint(9 if service==9 else 0,family)
    listener.bind((address(family,service,last),0))
    listener.listen()
    client=endpoint(peer,family)
    client.connect(listener.getsockname())
    server,_=listener.accept()
    server.settimeout(3)
    stack.enter_context(server)
    if service!=9:
        # The same live listener must explicitly refuse customer ingress.
        with endpoint(1,family) as blocked:
            try:
                blocked.connect(listener.getsockname())
            except ConnectionRefusedError:
                pass
            else:
                raise AssertionError("customer connected to protected listener")
    return client,server


def exchange(pair):
    for src,dst in (pair,pair[::-1]):
        payload=os.urandom(24)
        src.sendall(payload)
        data=b""
        while len(data)<len(payload):
            part=dst.recv(len(payload)-len(data))
            assert part
            data+=part
        assert data==payload


def denied(pair):
    # A timeout or a local socket error cannot prove revocation. The firewall
    # must reset each sender, with no bytes arriving at the other endpoint.
    for sender,receiver in (pair,pair[::-1]):
        sender.sendall(b"revoked")
        try:
            sender.recv(1)
        except ConnectionResetError:
            pass
        else:
            raise AssertionError("expected explicit TCP reset")
        if receiver is pair[1]:
            assert not select.select([receiver],[],[],0.05)[0]
    for end in pair:
        assert end.recv(1)==b""


def drain(pairs):
    # Do not let a delayed ACK from the positive baseline trigger a reset
    # before the first post-restore probe. Linux tcp_info.tcpi_unacked.
    deadline=time.monotonic()+3
    for pair in pairs:
        for end in pair:
            while int.from_bytes(end.getsockopt(socket.IPPROTO_TCP,socket.TCP_INFO,28)[24:28],
                                 sys.byteorder):
                assert time.monotonic()<deadline
                time.sleep(.01)


def ready(stage):
    print(stage,flush=True)
    assert input()==stage


with ExitStack() as stack:
    stable=[connect(peer,family,service,last) for family in families
            for peer,service,last in ((7,9,2),(8,9,2),(8,8,1),(7,7,1),(5,9,2),(3,9,3))]
    expiring=[connect(4,f) for f in families]
    for pair in stable+expiring:
        exchange(pair)
    ready("open")
    renewed=[connect(3,f) for f in families]
    unknown=[connect(1,f) for f in families]
    blocked=[connect(2,f) for f in families]
    for f in families:
        for service in (7,8):
            exchange(connect(service,f,service,1))
    for stage in ("cutoff","renewed","rejected","restore"):
        for pair in stable+expiring+renewed+unknown+blocked:
            exchange(pair)
        if stage=="restore":
            drain(expiring+unknown+blocked)
        ready(stage)
    for pair in expiring+unknown+blocked:
        denied(pair)
    for pair in stable+renewed:
        exchange(pair)
    for f in families:
        exchange(connect(4,f,9,3))
    print("complete",flush=True)
os.close(router)
