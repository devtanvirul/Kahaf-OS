"""A real Chrome of a device that got the owner's authority file: no warning for
the router, and no other address with the same key. Needs root for the network
namespace, Chrome and certutil."""
import http.server
import os
import pwd
import re
import shutil
import ssl
import subprocess
import sys
import threading
from pathlib import Path

from playwright.sync_api import sync_playwright

tmp, admin = Path(sys.argv[1]), sys.argv[2]
assert os.geteuid() == 0 and os.readlink("/proc/self/ns/net") != sys.argv[3]
nobody = pwd.getpwnam("nobody")
HOME, FAR, OTHER = "10.23.1.1", "10.99.0.1", "10.23.1.9"
store = tmp / "store"
store.mkdir(mode=0o700)
(store / "remote").mkdir(mode=0o700)
for one in (store, store / "remote"):
    os.chown(one, nobody.pw_uid, nobody.pw_gid)
ca = store / "ca"


def make(*args):
    subprocess.run([admin, *args], check=True, timeout=10, user=nobody.pw_uid, group=nobody.pw_gid, extra_groups=[])


make("ca-init", store, HOME, FAR)
make("tls-init", store, HOME, ca)
make("tls-init", store / "remote", FAR, ca)
# What a thief of the key would make: another address, and a name.
(tmp / "names").write_text(f"subjectAltName=IP:{OTHER},DNS:bank.example\nextendedKeyUsage=serverAuth\nbasicConstraints=critical,CA:FALSE\n"
                           "keyUsage=critical,digitalSignature\nauthorityKeyIdentifier=keyid\n")
forged = tmp / "forged.key", tmp / "forged.crt"
request = subprocess.check_output(["openssl", "req", "-new", "-newkey", "ec", "-pkeyopt", "ec_paramgen_curve:prime256v1", "-nodes",
                                   "-keyout", forged[0], "-subj", "/CN=x"], stderr=subprocess.DEVNULL)
subprocess.run(["openssl", "x509", "-req", "-CA", ca / "server.crt", "-CAkey", ca / "server.key", "-days", "90", "-set_serial", "9",
                "-extfile", tmp / "names", "-out", forged[1]], input=request, check=True, stderr=subprocess.DEVNULL)
subprocess.run(["ip", "link", "set", "lo", "up"], check=True)


class Page(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        self.send_response(200)
        self.send_header("Content-Length", "2")
        self.end_headers()
        self.wfile.write(b"ok")

    def log_message(self, *args):
        pass


for address, key, cert in ((HOME, store / "tls/server.key", store / "tls/server.crt"),
                           (FAR, store / "remote/tls/server.key", store / "remote/tls/server.crt"), (OTHER, *forged)):
    subprocess.run(["ip", "address", "add", address + "/32", "dev", "lo"], check=True)
    server = http.server.ThreadingHTTPServer((address, 8443), Page)
    server.handle_error = lambda *args: None  # Chrome ends the handshakes that it refuses.
    context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    context.load_cert_chain(cert, key)
    server.socket = context.wrap_socket(server.socket, server_side=True, do_handshake_on_connect=False)
    threading.Thread(target=server.serve_forever, daemon=True).start()

device = tmp / "device"
database = device / ".pki/nssdb"
database.mkdir(parents=True)


def opens(*addresses, args=()):
    with sync_playwright() as pw:
        browser = pw.chromium.launch(executable_path=shutil.which("google-chrome") or shutil.which("chromium") or "/opt/pw-browsers/chromium",
                                     args=["--no-proxy-server", *args], env={**os.environ, "HOME": str(device)})
        seen = []
        for address in addresses:
            tab = browser.new_page()
            try:
                seen.append(tab.goto(f"https://{address}:8443/", timeout=20000).status)
            except Exception as problem:
                seen.append(re.search("ERR_[A-Z_]+|$", str(problem)).group() or repr(problem))
        browser.close()
        return seen


bank = "--host-resolver-rules=MAP bank.example " + OTHER
subprocess.run(["certutil", "-d", f"sql:{database}", "-N", "--empty-password"], check=True, timeout=30)
seen = opens(HOME, FAR)
assert seen == ["ERR_CERT_AUTHORITY_INVALID"] * 2, seen
subprocess.run(["certutil", "-d", f"sql:{database}", "-A", "-t", "C,,", "-n", "Kahaf", "-i", ca / "server.crt"], check=True, timeout=30)
seen = opens(HOME, FAR, OTHER, "bank.example", args=[bank])
assert seen[:2] == [200, 200] and all(str(one).startswith("ERR_CERT") for one in seen[2:]), seen
print("PASS own authority in Chrome: no warning for the router's two addresses, a stolen key opens no other address and no name")
