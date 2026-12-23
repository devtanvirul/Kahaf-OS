"""Run dedicated-interface tests only inside a new empty Linux network namespace."""
import os
import socket
import subprocess
import sys
from management import lib, loopback

bind = lib.management_socket


def rejects():
    for mgmt, other, ip in [
        (b"", None, b"127.0.0.1"), (b"lo", None, b"0.0.0.0"),
        (b"lo", None, b"::"), (b"lo", None, b"::ffff:127.0.0.1"),
        (b"lo", None, b"10.0.0.1"), (b"lo", b"lo", b"127.0.0.1"),
        (b"no-such-if", b"unknown", b"10.0.0.1")]:
        assert bind(mgmt, other, ip, 0) == -1
    with loopback(0) as s:
        assert s.getsockopt(socket.SOL_SOCKET, socket.SO_BINDTODEVICE, 16) == b"lo\0"
        assert s.getsockname()[0] == "127.0.0.1"
        assert not os.get_inheritable(s.fileno())


def ip(*args):
    subprocess.run(["ip", *args], check=True, timeout=5)


def client(ns, address, port, expected):
    probe = """import socket, sys
with socket.socket(int(sys.argv[1])) as s:
    s.settimeout(1)
    ok = s.connect_ex((sys.argv[2], int(sys.argv[3]))) == 0
    assert ok == (sys.argv[4]=='yes'), (sys.argv[2], ok, sys.argv[4])
"""
    family = socket.AF_INET6 if ":" in address else socket.AF_INET
    subprocess.run(["nsenter", "-t", str(ns.pid), "-n", sys.executable, "-c",
                    probe, str(int(family)), address, str(port), "yes" if expected else "no"],
                   check=True, timeout=5)


def peer(name, i):
    proc = subprocess.Popen(["unshare", "--net", "sh", "-c", "echo ready; exec sleep 180"],
                            stdout=subprocess.PIPE)
    assert proc.stdout.readline() == b"ready\n"
    link(name, i, proc)
    return proc


def link(name, i, proc):
    peer_name = f"peer{i}"
    ip("link","add",name,"type","veth","peer","name",peer_name)
    ip("link","set",peer_name,"netns",str(proc.pid))
    ip("link","set",name,"up")
    ip("addr","add",f"10.23.{i}.1/24","dev",name)
    ip("-6","addr","add",f"fd42:{i}::1/64","dev",name,"nodad")
    def inside(*args):
        subprocess.run(["nsenter","-t",str(proc.pid),"-n","ip",*args],check=True,timeout=5)
    inside("link","set","lo","up")
    inside("link","set",peer_name,"up")
    inside("addr","add",f"10.23.{i}.2/24","dev",peer_name)
    inside("-6","addr","add",f"fd42:{i}::2/64","dev",peer_name,"nodad")
    if i==2:
        inside("route","add","10.23.1.1/32","via","10.23.2.1")
        inside("-6","route","add","fd42:1::1/128","via","fd42:2::1")


def isolated():
    if socket.if_nameindex() != [(1, "lo")] or os.stat("/proc/self/ns/net")==os.stat("/proc/1/ns/net"):
        raise RuntimeError("Expected an empty disposable network namespace")
    ip("link","set","lo","up")
    admin = peer("management", 1)
    customer = peer("customer", 2)
    try:
        for ipaddr in ("0.0.0.0","::","127.0.0.1","::1","::ffff:10.23.1.1","224.0.0.1"):
            assert bind(b"management",b"customer",ipaddr.encode(),0) == -1
        for family, address in [(socket.AF_INET,"10.23.1.1"),(socket.AF_INET6,"fd42:1::1")]:
            raw = address.encode()
            assert bind(b"management",b"management",raw,0) == -1
            assert bind(b"management",b"missing",raw,0) == -1
            assert bind(b"customer",b"management",raw,0) == -1
            # Control socket proves that both clients have a route to this exact IP.
            with socket.socket(family) as control:
                control.bind((address,0))
                control.listen()
                for ns in (admin, customer):
                    client(ns, address, control.getsockname()[1], True)
            fd = bind(b"management",b"customer",raw,0)
            assert fd >= 0
            with socket.socket(fileno=fd) as listener:
                listener.listen()
                port = listener.getsockname()[1]
                client(admin,address,port,True)
                client(customer,address,port,False)
                client(admin,address,port,True)
                if family == socket.AF_INET6:
                    assert listener.getsockopt(socket.IPPROTO_IPV6,socket.IPV6_V6ONLY)==1
            print("PASS",address,"both routed, only management accepted by bound socket")
        from tls_interfaces import test_tls
        test_tls(admin, customer, client, link)
    finally:
        for proc in (admin, customer):
            proc.terminate()
            proc.wait(timeout=5)


if __name__ == "__main__":
    if sys.argv[1:] == ["isolated"]:
        isolated()
    rejects()
    print("PASS loopback binding and invalid configurations")
