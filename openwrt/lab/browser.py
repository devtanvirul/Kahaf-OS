"""Only inside a disposable network namespace with two private TAP links."""
import errno
import hashlib
import base64
from pathlib import Path
import shutil
import secrets
import re
import socket
import ssl
import subprocess
import sys
import time

from playwright.sync_api import sync_playwright, expect

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tests"))
sys.path.insert(1, str(Path(__file__).resolve().parent))
import billing_flow
import luci_setup

ip = "10.23.1.1"
host = ip + ":8443"
origin = "https://" + host
cert = "extra/etc/kahaf/tls/server.crt"
installed = sys.argv[1] == "--installed"
if installed:
    sys.argv.pop(1)
    cert = "guest.crt"
password = Path("extra/lab-password").read_text()


def wait_for(stage):
    marker = "KAHAF_BROWSER_" + stage
    until = time.monotonic() + 120  # Several checks run in the guest between two stages.
    while time.monotonic() < until:
        data = Path("console").read_text(errors="replace")
        if marker in data:
            return
        assert guest.poll() is None and "KAHAF_LAB_FAILED" not in data, stage
        time.sleep(.2)
    raise TimeoutError(stage)


def ack(stage):
    guest.stdin.write((stage + "\n").encode())
    guest.stdin.flush()


def isolation():
    # Require a positive control from the same source to the same destination.
    subprocess.run(["ping", "-I", "10.23.2.2", "-c", "2", "-W", "2", ip], check=True)
    for dst in (ip, "10.23.2.1"):
        with socket.socket() as s:
            s.settimeout(2)
            s.bind(("10.23.2.2", 0))
            assert s.connect_ex((dst, 8443)) in (errno.ECONNREFUSED, errno.EAGAIN, errno.ETIMEDOUT)
    print("PASS customer ingress denied on both addresses with routed ICMP control")


def request(raw, expected, split=False):
    with socket.create_connection((ip, 8443), timeout=12) as conn:
        with ctx.wrap_socket(conn, server_hostname=ip) as client:
            if split:
                headers, body = raw.split("\r\n\r\n", 1)
                client.sendall((headers+"\r\n\r\n").encode())
                time.sleep(.05)
                client.sendall(body.encode())
            else:
                client.sendall(raw.encode())
            response = client.makefile("rb").read()
    assert response.startswith(f"HTTP/1.1 {expected} ".encode()), expected
    assert b"Cache-Control: no-store" in response
    assert b"frame-ancestors 'none'" in response


def protocol():
    get = f"GET / HTTP/1.1\r\nHost: {host}\r\n"
    post = (f"POST /api/customers HTTP/1.1\r\nHost: {host}\r\nOrigin: {origin}\r\n"
            "Content-Type: application/octet-stream\r\nContent-Length: 1\r\n")
    request(get+"\r\n", 200)
    request(post+"\r\n0", 403)
    for malformed in (
        get.replace(host, "other"), get.replace("/", "/../state"),
        get+"hOST: other\r\n", get+"X-Forwarded-For: 127.0.0.1\r\n",
        post.replace(f"Origin: {origin}\r\n", ""),
        post.replace(origin, "https://other"), post.replace("customers", "pay"),
        post.replace("Length: 1", "Length: 257"), post+"Content-Length: 1\r\n",
        post+"Transfer-Encoding: chunked\r\n", post.replace("Origin:", " Origin:"),
    ):
        request(malformed+"\r\n"+("0" if malformed.startswith("POST ") else ""), 400)
    print("PASS verified TLS, restricted routes, framing, authority, origin and session checks")


def enrollment_test(page):
    code = Path("extra/lab-code-" + mode).read_text()
    route = "setup" if mode == "fresh" else "recover"
    expect(page.locator("#next")).to_be_enabled()
    assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
    assert page.evaluate("""async () => (await fetch('/api/login', {
        method:'POST', body:'bad', headers:{'Content-Type':'application/octet-stream'}
    })).status""") == 400
    # A cross-origin or wrong-mode submission must never reach a writer.
    raw = (f"POST /api/{route} HTTP/1.1\r\nHost: {host}\r\nOrigin: {origin}\r\n"
           "Content-Type: application/octet-stream\r\nContent-Length: 16\r\n"
           "X-Kahaf-Code: " + "0"*32 + "\r\n\r\n" + "a"*16)
    request(raw.replace(origin, "https://invalid.example"), 400, split=True)
    request(raw.replace("/api/"+route, "/api/"+("setup" if route=="recover" else "recover")), 400)
    for attempt in range(2):
        page.locator("#code").fill("0"*32 if not attempt else code)
        page.locator("#next").click()
        page.locator("#password").fill(chosen)
        page.locator("#confirm").fill("different")
        page.locator("#next").click()
        expect(page.locator("#error")).to_contain_text("not the same")
        page.locator("#confirm").fill(chosen)
        with page.expect_response(origin+"/api/"+route) as result:
            page.locator("#next").click()
        assert result.value.status == (403 if not attempt else 201)
        if not attempt:
            expect(page.locator("#code")).to_be_visible()
    expect(page.locator("#next")).to_have_text("Open the sign-in page")
    assert not page.context.cookies()
    wait_for("READY")
    page.locator("#next").click()
    expect(page.locator("#login")).to_be_visible()
    assert page.evaluate("""async route => (await fetch('/api/' + route, {
        method:'POST', body:'invalid', headers:{'Content-Type':'application/octet-stream'}
    })).status""", route) == 400
    if mode == "upgrade":
        page.locator("#password").fill(password)
        page.get_by_role("button", name="Sign in").click()
        expect(page.locator("#message")).to_have_text("Password not accepted.")
        assert not page.context.cookies()
    print("PASS browser", route, "wrong code, password mismatch, single use and return to login")


def chrome(pw, pem):
    """A browser whose owner has accepted exactly this certificate."""
    pub = subprocess.check_output(["openssl", "x509", "-pubkey", "-noout"], input=pem.encode())
    der = subprocess.check_output(["openssl", "pkey", "-pubin", "-outform", "DER"], input=pub)
    pin = base64.b64encode(hashlib.sha256(der).digest()).decode()
    return pw.chromium.launch(executable_path=shutil.which("google-chrome"),
                              args=["--ignore-certificate-errors-spki-list="+pin, "--no-proxy-server"])


def browser_test():
    with sync_playwright() as pw:
        browser = chrome(pw, Path(cert).read_text())
        page = browser.new_page(viewport={"width": 360, "height": 780})
        page.set_default_timeout(18000)
        expect.set_options(timeout=18000)
        page.goto(origin)
        if installed:
            enrollment_test(page)
            protocol()
            page.locator("#password").fill(chosen)
            page.get_by_role("button", name="Sign in").click()
            expect(page.locator("#message")).to_have_text("No customers yet.")
            assert not page.locator("article").count()
            cookie, = page.context.cookies()
            assert cookie["secure"] and cookie["httpOnly"] and cookie["sameSite"] == "Strict"
            page.locator("#exit").click()
            expect(page.locator("#login")).to_be_visible()
            assert not page.context.cookies()
            print("PASS installed APK, pinned TLS, private login, empty registry and logout")
            ack("INSTALLED")
            if mode == "fresh":
                for stage, step in (("CLOCK", billing_flow.clock), ("BILLING", billing_flow.write),
                                    ("RETAINED", billing_flow.keep),
                                    ("SERVICES", billing_flow.services),
                                    ("WIFI", billing_flow.guest_wifi), ("DHCP", billing_flow.guest_dhcp),
                                    ("UPLINK", billing_flow.guest_uplink), ("GUEST", billing_flow.guest_visitors),
                                    ("READONLY", billing_flow.readonly)):
                    wait_for(stage)
                    step(page, origin, chosen)
                    isolation()
                    ack(stage)
                wait_for("LUCI")
                luci_setup.run(browser, lambda pem: chrome(pw, pem), ip, password, secrets.token_hex(20))
                ack("LUCI")
            browser.close()
            return
        button = page.get_by_role("button", name="Devices · 1 / 2")

        def login():
            page.locator("#password").fill(password)
            page.get_by_role("button", name="Sign in").click()
            expect(page.locator("article")).to_have_count(2)
            # Two cards are rendered before the final empty-page response.
            # Interrupt only an idle session, never its pending initial read.
            expect(page.locator("#more")).to_be_hidden()
            expect(page.locator("#more")).to_be_enabled()
            page.get_by_role("button", name="Customers", exact=True).click()
            expect(button).to_be_visible()
            expect(page.locator("#message")).to_have_text("")
            expect(page.locator("article h2").first).to_have_text("নাদিয়া <img src=x>")
            assert not page.locator("img").count() and not page.evaluate("document.cookie")
            cookie, = page.context.cookies()
            assert cookie["secure"] and cookie["httpOnly"] and cookie["sameSite"] == "Strict"

        login()
        kept, = page.context.cookies()
        status = page.evaluate("""async () => (await fetch('/api/customers', {
          method:'POST', body:'0', headers:{'Content-Type':'application/octet-stream',
          'X-Kahaf-CSRF':'0'.repeat(64)}})).status""")
        # The refusal leaves the cookie, which may belong to a newer sign-in. Alone it opens nothing.
        assert status == 403 and [one["value"] for one in page.context.cookies()] == [kept["value"]]
        # The reload of the tab stays signed in. Then a new sign-in with the password.
        page.reload()
        expect(page.locator("#login")).to_be_hidden()
        expect(page.locator("article h2").first).to_have_text("নাদিয়া <img src=x>")
        page.locator("#exit").click()
        login()
        print("PASS invalid CSRF denied with real session, whose cookie stays")
        ack("READY")
        wait_for("RECOVERED")
        button.click()
        expect(page.locator("#message")).to_contain_text("sign in again")
        stale, = page.context.cookies()
        assert not page.locator("article").count()
        login()
        assert page.context.cookies()[0]["value"] != stale["value"]
        button.click()
        expect(page.locator("code")).to_have_text("02:AB:00:00:00:11")
        page.locator("#exit").click()
        expect(page.locator("#login")).to_be_visible()
        assert not page.context.cookies()
        ack("RECOVERED")
        wait_for("STOPPED")
        page.locator("#password").fill(password)
        page.get_by_role("button", name="Sign in").click()
        expect(page.locator("#message")).to_contain_text("service unavailable")
        ack("STOPPED")
        browser.close()
    print("PASS Chrome to guest TLS, service recovery, reauthentication, devices, logout and stop")


with open("console", "wb") as out:
    guest = subprocess.Popen(sys.argv[1:], stdin=subprocess.PIPE, stdout=out, stderr=out)
    try:
        wait_for("ENROLL" if installed else "READY")
        if installed:
            log = Path("console").read_text(errors="replace")
            mode = re.search(r"KAHAF_ENROLL_MODE (fresh|upgrade)", log).group(1)
            chosen = secrets.token_hex(24)
            prior, current = re.findall(r"-----BEGIN CERTIFICATE-----.*?-----END CERTIFICATE-----", log, re.S)
            Path(cert).write_text(current+"\n")
            for untrusted in (ssl.create_default_context(), ssl.create_default_context(cadata=prior)):
                with socket.create_connection((ip, 8443), timeout=8) as raw:
                    try:
                        untrusted.wrap_socket(raw, server_hostname=ip)
                    except ssl.SSLCertVerificationError:
                        continue
                    raise AssertionError("Unexpected enrollment trust")
            print("PASS default trust and previous certificate rejected")
        ctx = ssl.create_default_context(cafile=cert)
        if installed:
            request(f"GET / HTTP/1.1\r\nHost: {host}\r\n\r\n", 200)
        else:
            protocol()
        isolation()
        browser_test()
        # The guest still restarts, checks what an upgrade keeps and removes the
        # package. install.sh limits the whole run.
        assert guest.wait(timeout=120) == 0  # The last package steps took 56 seconds in CI.
    finally:
        if guest.poll() is None:
            guest.kill()
            guest.wait()
