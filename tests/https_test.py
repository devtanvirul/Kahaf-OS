"""Synthetic database and ephemeral certificate only."""
from contextlib import contextmanager
import hashlib
import http.client
import json
from pathlib import Path
import secrets
import shutil
import ssl
import subprocess
import sys
from urllib.parse import urlsplit

from playwright.sync_api import sync_playwright, expect
import server

root = Path(sys.argv[1])
original = hashlib.sha256((root / "billing.db").read_bytes()).digest()
context = ssl.create_default_context(cafile=str(root / "server.crt"))
password = secrets.token_hex(16)


@contextmanager
def running():
    proc = subprocess.Popen([sys.executable, "host/server.py", "serve", str(root), "0"],
                            stdout=subprocess.PIPE, text=True)
    try:
        url = proc.stdout.readline().strip()
        assert url.startswith("https://127.0.0.1:")
        yield url
    finally:
        proc.terminate()
        assert proc.wait(timeout=10) == 0


def request(route, data, status, headers=None, method="POST"):
    u = urlsplit(url)
    conn = http.client.HTTPSConnection(u.hostname, u.port, context=context, timeout=5)
    hdr = {"Content-Type": "application/json", "Origin": url}
    hdr.update(headers or {})
    conn.request(method, "/api/" + route, json.dumps(data), hdr)
    resp = conn.getresponse()
    payload = resp.read()
    conn.close()
    assert resp.status == status, (route, resp.status, status)
    assert resp.getheader("Cache-Control") == "no-store"
    assert "Access-Control-Allow-Origin" not in resp.headers
    if status != 200:
        assert payload == b"{}"
    return json.loads(payload), resp.getheader("Set-Cookie")


server.provision(root, password.encode())
try:
    server.provision(root, password.encode())
    raise AssertionError("unexpected overwrite")
except ValueError:
    pass
assert password.encode() not in server.private(root / "admin.verifier")
with running() as url:
    creds = {"password": password}
    start = {"after": "0"}
    request("login", creds, 403, {"Origin": "https://portal.invalid"})
    request("login", creds, 403, {"Host": "portal.invalid"})
    request("login", creds, 403, {"Sec-Fetch-Site": "cross-site"})
    request("login", {"password": "a"*2050}, 400)
    request("login", {"password": "bad"}, 403)
    request("customers", start, 403)
    request("usage", {}, 404)
    request("billing", {}, 404)
    request("quote", {}, 404)
    request("device-review", {}, 404)
    request("rates", {}, 404)
    request("rates-review", {}, 404)
    request("plan", {}, 404)
    request("plan-review", {}, 404)
    request("profile", {}, 404)
    request("customer-review", {}, 404)
    request("customer-confirm", {}, 404)
    request("note", {}, 404)
    request("collection", {}, 404)
    request("review", {}, 404)
    request("confirm", {}, 404)
    request("customers", start, 404, method="GET")
    request("portal", {}, 404)
    result, cookie = request("login", creds, 200)
    assert all(v in cookie for v in ["HttpOnly", "Secure", "SameSite=Strict", "Path=/"])
    h = {"Cookie": cookie.split(";")[0]}
    request("customers", start, 403, h)
    h["X-Kahaf-CSRF"] = result["csrf"]
    request("customers", start, 403, dict(h, Origin="https://portal.invalid"))
    request("customers", {"after": "9223372036854775808"}, 400, h)
    request("customers", {"after": 1}, 400, h)
    request("pay", {}, 404, h)
    request("recover", {}, 404, h)
    request("customers", start, 403, dict(h, Origin="https://127.0.0.1:1"))
    request("customers", start, 403, dict(h, Origin="null"))
    assert request("customers", {"after":"1"}, 200, h)[0]["id"] == "9007199254740993"
    assert request("devices", dict(start, owner="9007199254740993"), 200, h)[0] is None
    request("logout", {}, 200, h)
    request("customers", start, 403, h)
    result, cookie = request("login", creds, 200)
    previous = {"Cookie":cookie.split(";")[0], "X-Kahaf-CSRF":result["csrf"]}
    with sync_playwright() as p:
        browser = p.chromium.launch(executable_path=shutil.which("google-chrome") or shutil.which("chromium"))
        page = browser.new_page(ignore_https_errors=True, viewport={"width": 360, "height": 780})
        page.goto(url)
        page.locator("#password").fill(password)
        page.get_by_role("button", name="Sign in").click()
        expect(page.locator("article")).to_have_count(2)
        expect(page.locator("article h2").first).to_have_text("নাদিয়া <img src=x>")
        assert not page.locator("img").count()
        assert not page.evaluate("document.cookie")
        assert page.evaluate("document.documentElement.scrollWidth<=innerWidth")
        page.get_by_role("button", name="Devices · 1 / 2").click()
        expect(page.locator("code")).to_have_text("02:AB:00:00:00:11")
        page.locator("#exit").click()
        expect(page.locator("#login")).to_be_visible()
        assert not page.context.cookies()
        assert not page.locator("article").count()
        browser.close()

new = secrets.token_hex(16)
server.provision(root, new.encode(), rotate=True)
with running() as url:
    request("customers", start, 403, previous)
    request("login", creds, 403)
    request("login", {"password":new}, 200)
assert original == hashlib.sha256((root / "billing.db").read_bytes()).digest()
print("PASS loopback TLS, origin, session, CSRF, Chrome login, safe rendering, logout, rotation and unchanged DB")
