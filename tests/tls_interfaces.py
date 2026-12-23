"""Exercise the packaged listener source unprivileged in the existing veth lab."""
from pathlib import Path
import os
import socket
import subprocess
import sys
import tempfile
import time


# Notes the system log lines, which a test cannot read back.
LOG = """#include <stdarg.h>
#include <stdio.h>
void __wrap_syslog(int level,const char *format,...)
{
    FILE *f=fopen(LOG,"a");
    va_list all;
    (void)level;
    if (!f) return;
    va_start(all,format);
    vfprintf(f,format,all);
    va_end(all);
    fputc('\\n',f);
    fclose(f);
}
"""


def ip(*args):
    subprocess.run(["ip", *args], check=True, timeout=5)


def listening():
    """Local addresses on the panel port, as the kernel names them."""
    rows = [line.split() for table in Path("/proc/self/net").glob("tcp*") for line in table.read_text().splitlines()[1:]]
    return [row[1] for row in rows if row[3] == "0A" and row[1].endswith(":20FB")]


def waits(check, what, limit=6):
    end = time.monotonic() + limit
    while not check():
        assert time.monotonic() < end, what
        time.sleep(.1)


def test_waiting(start, probe, log, cert, admin, customer, client, link):
    """The networks may come late, go and return. The panel follows by itself."""
    ADDRESS, OWN = "10.23.1.1", ["0101170A:20FB"]
    inside = ["nsenter", "-t", str(admin.pid), "-n"]

    def said():
        return log.read_text().splitlines() if log.exists() else []

    def serves():
        waits(lambda: listening() == OWN, "listening")
        probe(ADDRESS)
        client(customer, ADDRESS, 8443, False)

    def silent(why):
        waits(lambda: said()[-1:] == ["Not started yet: " + why], why)
        time.sleep(4.5)  # Two more attempts, and still one line.
        assert server.poll() is None and not listening() and len(said()) == lines + 1, said()

    log.unlink(missing_ok=True)
    ip("link", "del", "management")
    server = start("management", "customer", ADDRESS)
    lines = 0
    try:
        silent("the own network is not there")
        ip("link", "del", "customer")
        link("management", 1, admin)
        lines = 1
        silent("the customer network is not there")
        link("customer", 2, customer)
        serves()
        assert said()[2:] == ["Started after waiting"]
        # Another interface with this name: the open session ends and new ones work.
        holder = subprocess.Popen([*inside, sys.executable, "-c", """
import socket, ssl, sys
raw = socket.create_connection((sys.argv[1], 8443), timeout=5)
tls = ssl.create_default_context(cafile=sys.argv[2]).wrap_socket(raw, server_hostname=sys.argv[1])
print("open", flush=True)
sys.stdin.read()
""", ADDRESS, cert], stdin=subprocess.PIPE, stdout=subprocess.PIPE)
        assert holder.stdout.readline() == b"open\n"
        children = Path(f"/proc/{server.pid}/task/{server.pid}/children")
        waits(lambda: len(children.read_text().split()) == 1, "session")
        old = socket.if_nametoindex("management")
        ip("link", "del", "management")
        link("management", 1, admin)
        assert socket.if_nametoindex("management") != old
        waits(lambda: not children.read_text().split(), "old session", 5)  # Its own limit is 12 seconds.
        holder.communicate(timeout=5)
        serves()
        # The address goes, also to the customers, and comes back.
        lines = len(said())
        ip("addr", "del", ADDRESS + "/24", "dev", "management")
        ip("addr", "add", ADDRESS + "/24", "dev", "customer")
        silent("the address is not on the own network")
        ip("addr", "del", ADDRESS + "/24", "dev", "customer")
        ip("addr", "add", ADDRESS + "/24", "dev", "management")
        serves()
        # Without the customer network the own one keeps its panel.
        ip("link", "del", "customer")
        time.sleep(2.5)
        probe(ADDRESS)
        link("customer", 2, customer)
        serves()
        used = Path(f"/proc/{server.pid}/stat").read_text().rsplit(")", 1)[1].split()[11:13]
        assert sum(map(int, used)) < 50, used  # Half a second of processor time.
        assert server.poll() is None
    finally:
        server.terminate()
        output = server.communicate(timeout=5)[0]
    assert output == b"", output
    log.unlink()
    with socket.socket() as other:
        other.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        other.bind((ADDRESS, 8443))
        other.listen()
        server = start("management", "customer", ADDRESS)
        waits(lambda: said() == ["Not started yet: the port is taken"], "port")
    try:
        serves()
    finally:
        server.terminate()
        server.wait(timeout=3)
    print("PASS native TLS waits for both networks, follows a new interface and never leaves its address")


def test_tls(admin, customer, client, link):
    # Build and create a short-lived IP certificate as nobody, inside the lab.
    user = dict(user=65534, group=65534, extra_groups=[])
    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)
        os.chown(root, 65534, 65534)
        binary, log = root / "httpsd", root / "log"
        (root / "log.c").write_text(LOG)
        key, cert = root / "server.key", root / "server.crt"
        subprocess.run(["cc", "-std=c11", "-Wall", "-Wextra", "-Werror", "-pedantic",
                        "-DPANEL_LIBRARY", "-Inative", "-Wl,--wrap=syslog", f'-DLOG="{log}"', root / "log.c", f'-DTLS_DIR="{root}/"',
                        f'-DASSETS="{root}/"', "native/panel/https.c", "native/panel/enroll.c", "native/panel/adapter.c",
                        "native/management.c", "-lssl", "-lcrypto", "-o", binary],
                       check=True, **user)
        subprocess.run(["openssl", "req", "-x509", "-nodes", "-days", "1", "-newkey", "ec",
                        "-pkeyopt", "ec_paramgen_curve:P-256", "-subj", "/CN=lab",
                        "-addext", "subjectAltName=IP:10.23.1.1,IP:fd42:1::1",
                        "-keyout", key, "-out", cert], check=True, **user)
        subprocess.run(["cp", "host/index.html", root], check=True, **user)
        cmd = [binary, "management", "customer"]
        key.chmod(0o644)
        assert subprocess.run(cmd+["10.23.1.1"], timeout=3, **user).returncode == 1
        key.chmod(0o600)
        for args in (["management", "management", "10.23.1.1"],
                     ["lo", "customer", "10.23.1.1"], ["lo", "-", "10.23.1.1"],
                     ["management", "lo", "10.23.1.1"],
                     ["management", "customer", "10.23.1.9"],
                     ["management", "customer", "0.0.0.0"]):
            assert subprocess.run([binary, *args], timeout=3, **user).returncode == 1, args
        # The address belongs to the other network: it waits and binds nothing.
        wrong = subprocess.Popen([binary, "customer", "management", "10.23.1.1"], **user)
        time.sleep(3)
        assert wrong.poll() is None and not listening()
        wrong.terminate()
        wrong.wait(timeout=3)
        # Setting the password does not wait: its page tells the owner at once.
        assert subprocess.run([*cmd[:2], "missing", "10.23.1.1", "setup"], input=b"0" * 32, timeout=3, **user).returncode == 1
        probe = """
import http.client, ssl, sys
ctx = ssl.create_default_context(cafile=sys.argv[2])
conn = http.client.HTTPSConnection(sys.argv[1],8443,context=ctx,timeout=4)
conn.request("GET", "/")
r = conn.getresponse()
assert r.status == 200 and b"Kahaf OS" in r.read()
"""
        for address in ("10.23.1.1", "fd42:1::1"):
            for attempt in range(2):
                server = subprocess.Popen(cmd+[address], **user)
                try:
                    time.sleep(.25)
                    assert server.poll() is None
                    subprocess.run(["nsenter", "-t", str(admin.pid), "-n", sys.executable,
                                    "-c", probe, address, cert], check=True, timeout=8)
                    client(customer, address, 8443, False)
                    assert server.poll() is None
                finally:
                    server.terminate()
                    server.wait(timeout=3)
            print("PASS native TLS management only, verified IP SAN and restart", address)

        def start(*args):
            return subprocess.Popen([binary, *args], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, **user)

        def reach(address):
            subprocess.run(["nsenter", "-t", str(admin.pid), "-n", sys.executable,
                            "-c", probe, address, cert], check=True, timeout=8)

        test_waiting(start, reach, log, cert, admin, customer, client, link)
