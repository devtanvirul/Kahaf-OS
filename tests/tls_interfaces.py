"""Exercise the packaged listener source unprivileged in the existing veth lab."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile
import time


def test_tls(admin, customer, client):
    # Build and create a short-lived IP certificate as nobody, inside the lab.
    user = dict(user=65534, group=65534, extra_groups=[])
    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)
        os.chown(root, 65534, 65534)
        binary = root / "httpsd"
        key, cert = root / "server.key", root / "server.crt"
        subprocess.run(["cc", "-std=c11", "-Wall", "-Wextra", "-Werror", "-pedantic",
                        "-DPANEL_LIBRARY", "-Inative", f'-DTLS_DIR="{root}/"',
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
                     ["customer", "management", "10.23.1.1"],
                     ["management", "customer", "0.0.0.0"]):
            assert subprocess.run([binary, *args], timeout=3, **user).returncode == 1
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
