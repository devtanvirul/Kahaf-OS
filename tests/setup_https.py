from contextlib import contextmanager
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

root = Path(sys.argv[1])
tls = ssl.create_default_context(cafile=str(root / "server.crt"))
pw = secrets.token_hex(16)


@contextmanager
def running(action):
    proc = subprocess.Popen([sys.executable, "host/server.py", action, str(root), "0"],
                            stdout=subprocess.PIPE, text=True)
    try:
        addr = proc.stdout.readline().strip()
        assert addr.startswith("https://127.0.0.1:")
        yield addr
    finally:
        proc.terminate()
        assert proc.wait(timeout=10) == 0


def post(route, body, expected, origin=None):
    conn = http.client.HTTPSConnection("127.0.0.1", urlsplit(url).port, context=tls, timeout=5)
    conn.request("POST", "/api/"+route, json.dumps(body),
                 {"Content-Type":"application/json", "Origin":origin or url})
    response = conn.getresponse()
    assert response.status == expected, response.status
    data = response.read()
    assert response.getheader("Cache-Control") == "no-store"
    assert pw.encode() not in data and code.encode() not in data
    conn.close()


with running("setup") as url:
    code = (root / "setup.code").read_text()
    values = {"code":code, "password":pw}
    post("login", {"password":pw}, 404)
    post("customers", {"after":"0"}, 404)
    post("setup", values, 403, "https://portal.invalid")
    post("setup", dict(values, code="wrong"), 403)
    post("setup", dict(values, password="bad"), 400)
    assert not (root / "state").exists()
    with sync_playwright() as p:
        browser = p.chromium.launch(executable_path=shutil.which("google-chrome") or shutil.which("chromium"))
        page = browser.new_page(ignore_https_errors=True, viewport={"width": 360, "height": 780})
        page.goto(url)
        assert code not in page.content()
        assert page.evaluate("document.documentElement.scrollWidth<=innerWidth")
        page.locator("#code").fill(code)
        page.locator("#password").fill(pw)
        page.locator("#repeat").fill("different")
        page.locator("button").click()
        expect(page.locator("#message")).to_have_text("Passwords do not match.")
        page.locator("#repeat").fill(pw)
        page.locator("button").click()
        expect(page.locator("#message")).to_contain_text("Admin access created.")
        browser.close()
    post("setup", values, 410)
    assert not (root / "setup.code").exists()
with running("serve-state") as url:
    post("setup", values, 404)
    post("login", {"password":pw}, 200)
print("PASS private browser setup, cross-origin denial, single claim and subsequent login")
