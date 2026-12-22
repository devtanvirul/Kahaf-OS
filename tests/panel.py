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
    expect(page.locator("article")).to_have_count(9)
    expect(page.locator("article h2").first).to_have_text("নাদিয়া <img src=x>")
    assert not page.locator("img").count()
    assert not page.evaluate("document.cookie")


def directory_search(page):
    term = page.locator("#find")
    state = page.locator("#accountState")
    visible = page.locator("article:visible h2")
    search = page.locator("#scan")
    expect(page.locator("#more")).to_be_enabled()
    for query, name in (("নাদিয়া", "নাদিয়া <img src=x>"), ("kh-001", "নাদিয়া <img src=x>"),
                        ("9007199254740993", "Second")):
        term.fill(query)
        expect(visible).to_have_text([name])
    term.fill("01700")
    expect(visible).to_have_count(2)
    state.select_option("Free")
    expect(visible).to_have_text(["Second"])
    state.select_option("Needs attention")
    expect(visible).to_have_text(["নাদিয়া <img src=x>"])
    page.locator("#resetFilters").click()
    term.fill("last customer")
    expect(visible).to_have_count(0)
    expect(page.locator("#matches")).to_contain_text("More to check")
    search.click()
    expect(visible).to_have_text(["Last customer"])
    expect(page.locator("#more")).to_be_hidden()
    term.fill("02:ab:00:00:00:11")
    search.click()
    expect(visible).to_have_text(["নাদিয়া <img src=x>"])
    term.fill("02AB00000011")
    expect(visible).to_have_count(1)
    term.fill("Missing customer")
    expect(page.locator("#matches")).to_have_text("No matching customers.")
    page.locator("#resetFilters").click()
    expect(visible).to_have_count(11)
    assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
    assert not page.evaluate("localStorage.length || sessionStorage.length || location.search")
    print("PASS mobile directory search, Bengali, exact ID, phone, MAC, state and pagination")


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
        expect(page.get_by_text("ব্যাকআপ তুলনা",exact=True)).to_have_count(0)
        for route in ("pair-review","pair-check","pair-cancel","traffic-preview","traffic-check","traffic-cancel"):
            response = page.request.post(url+"/api/"+route, data="01" if native else '{"frame":"01"}',
                headers={"Origin":url,"Content-Type":"application/octet-stream" if native else "application/json"})
            assert response.status == (400 if native else 404), (route,response.status)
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
            directory_search(page)
            page.get_by_role("button", name="Devices · 1 / 2").click()
            expect(page.locator("code")).to_have_text("02:AB:00:00:00:11")
            assert page.evaluate("document.documentElement.scrollWidth<=innerWidth")
            page.locator("#find").fill("01700")
            page.locator("#accountState").select_option("Free")
            page.locator("#exit").click()
            expect(page.locator("#login")).to_be_visible()
            expect(page.locator("#find")).to_have_value("")
            expect(page.locator("#accountState")).to_have_value("")
            assert not page.context.cookies() and not page.locator("article").count()
        browser.close()
    assert panel.poll() is None
finally:
    panel.terminate()
    assert panel.wait(timeout=10)==0
assert hashlib.sha256((state / "billing.db").read_bytes()).digest()==digest
print("PASS Chrome CGI panel" if native else "PASS Chrome panel", "to native service, unavailable, stale session, reconnect, devices, logout and unchanged DB")
