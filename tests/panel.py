"""An independently started native service with a persistent browser and HTTPS process."""
from contextlib import contextmanager
from pathlib import Path
import hashlib
import os
import secrets
import shutil
import subprocess
import sys
import time

from playwright.sync_api import sync_playwright, expect
import worker

root = Path(sys.argv[1])
runtime = root / "run"
runtime.mkdir(mode=0o700)
state = root / "state"
password = secrets.token_hex(20)
worker.credentials(state, password.encode(), "init")
digest = hashlib.sha256((state / "billing.db").read_bytes()).digest()


@contextmanager
def service():
    proc = subprocess.Popen([worker.BINARY, "service", state, runtime],
                            env=dict(os.environ, TZ="Asia/Dhaka"), stdin=subprocess.DEVNULL)
    try:
        until = time.monotonic()+10
        while worker.Service(root).exchange(b"\x01\x7f", 0)[0] != 4:
            assert proc.poll() is None and time.monotonic() < until
            time.sleep(.05)
        yield proc
    finally:
        if proc.poll() is None:
            proc.terminate()
            assert proc.wait(timeout=10) == 0


def login(page):
    page.locator("#password").fill(password)
    page.get_by_role("button", name="Sign in").click()


def signed_in(page):
    login(page)
    expect(page.locator("article")).to_have_count(2)
    expect(page.locator("article h2").first).to_have_text("নাদিয়া <img src=x>")
    assert not page.locator("img").count()
    assert not page.evaluate("document.cookie")


def denied(page, message):
    expect(page.locator("#message")).to_contain_text(message)
    expect(page.locator("#login")).to_be_visible()
    assert not page.context.cookies() and not page.locator("article").count()


native = sys.argv[2:] == ["native"]
args = ["tests/cgi_server.py", root] if native else ["host/server.py", "panel", root, "0"]
panel = subprocess.Popen([sys.executable, *args],
                         stdout=subprocess.PIPE, text=True)
try:
    url = panel.stdout.readline().strip()
    assert url.startswith("https://127.0.0.1:")
    with sync_playwright() as playwright:
        browser = playwright.chromium.launch(executable_path=shutil.which("google-chrome") or shutil.which("chromium"))
        page = browser.new_page(ignore_https_errors=True, viewport={"width":360,"height":780})
        page.goto(url)
        login(page)
        denied(page,"service unavailable")
        with service() as first:
            runtime.chmod(0o755)
            login(page)
            expect(page.locator("#password")).to_have_value("")
            assert not page.context.cookies()
            runtime.chmod(0o700)
            signed_in(page)
            if native:
                assert page.evaluate("""async () => (await fetch('/api/customers', {
                    method:'POST', body:'0', headers:{'Content-Type':'application/octet-stream',
                    'X-Kahaf-CSRF':'0'.repeat(64)}})).status""") == 403
                page.reload()
                signed_in(page)
            first.kill()
            first.wait(timeout=10)
            page.get_by_role("button", name="Devices · 1 / 2").click()
            denied(page,"service unavailable")
        with service():
            signed_in(page)
        with service():
            page.get_by_role("button", name="Devices · 1 / 2").click()
            denied(page,"sign in again")
            signed_in(page)
            page.get_by_role("button", name="Devices · 1 / 2").click()
            expect(page.locator("code")).to_have_text("02:AB:00:00:00:11")
            assert page.evaluate("document.documentElement.scrollWidth<=innerWidth")
            page.locator("#exit").click()
            expect(page.locator("#login")).to_be_visible()
            assert not page.context.cookies()
        browser.close()
    assert panel.poll() is None
finally:
    panel.terminate()
    assert panel.wait(timeout=10)==0
assert hashlib.sha256((state / "billing.db").read_bytes()).digest()==digest
print("PASS Chrome CGI panel" if native else "PASS Chrome panel", "to native service, unavailable, stale session, reconnect, devices, logout and unchanged DB")
