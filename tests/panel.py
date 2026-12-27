"""An independently started native service with a persistent browser and HTTPS process."""
from contextlib import contextmanager
from pathlib import Path
import hashlib
import os
import re
import secrets
import shutil
import subprocess
import sys
import time

from playwright.sync_api import sync_playwright, expect
import worker
from route import internet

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


def keyboard_sign_in(page):
    field = page.get_by_label("Admin password", exact=True)
    submit = page.get_by_role("button", name="Sign in", exact=True)
    page.keyboard.press("Tab")
    expect(field).to_be_focused()
    page.keyboard.type(password)
    page.keyboard.press("Tab")
    expect(submit).to_be_focused()
    page.keyboard.press("Enter")
    if native:
        # Overview is the first page. Reach the directory by keyboard only.
        expect(page.locator("#overview")).to_be_visible()
        tab = page.get_by_role("button", name="Overview", exact=True)
        page.keyboard.press("Tab")
        if page.locator("#exit").evaluate("el => el === document.activeElement"):
            page.keyboard.press("Tab")
        expect(tab).to_be_focused()
        expect(tab).to_have_attribute("aria-current", "page")
        page.keyboard.press("Tab")
        expect(page.get_by_role("button", name="Customers", exact=True)).to_be_focused()
        page.keyboard.press("Enter")
        expect(page.locator("#overview")).to_be_hidden()
    expect(page.locator("#directory")).to_be_visible()

    # The hidden form leaves either Sign out or the first filter as the next stop.
    search = page.get_by_label("Find a customer", exact=True)
    page.keyboard.press("Tab")
    if page.locator("#exit").evaluate("el => el === document.activeElement"):
        page.keyboard.press("Tab")
    expect(search).to_be_focused()
    page.keyboard.press("Tab")
    select = page.locator("#accountState")
    expect(select).to_be_focused()
    assert select.evaluate("""el => {
        const style = getComputedStyle(el);
        return el.matches(":focus-visible") && style.outlineStyle !== "none"
            && style.outlineStyle !== "hidden" && parseFloat(style.outlineWidth) > 0;
    }"""), "The keyboard-focused account filter needs a visible outline"
    page.keyboard.press("Shift+Tab")
    expect(search).to_be_focused()
    print("PASS keyboard-only sign-in, filter focus order and visible outline")


def keyboard_directory(page):
    # Continue from the focus left by keyboard_sign_in, without a mouse or focus().
    term = page.get_by_label("Find a customer", exact=True)
    more = page.locator("#more")
    scan = page.get_by_role("button", name="Search remaining records", exact=True)
    clear = page.get_by_role("button", name="Clear filters", exact=True)
    visible = page.locator("article:visible h2")
    expect(more).to_be_enabled()
    expect(term).to_be_focused()
    expect(clear).to_be_disabled()
    page.keyboard.type("last customer")
    expect(visible).to_have_count(0)
    expect(scan).to_be_visible()
    expect(scan).to_be_enabled()
    page.keyboard.press("Enter")
    expect(visible).to_have_text(["Last customer"])
    expect(more).to_be_hidden()
    expect(scan).to_be_hidden()
    expect(term).to_be_focused()
    page.keyboard.press("Tab")
    expect(page.locator("#accountState")).to_be_focused()
    page.keyboard.press("Tab")
    expect(clear).to_be_focused()
    page.keyboard.press("Space")
    expect(term).to_be_focused()
    expect(term).to_have_value("")
    expect(page.locator("#accountState")).to_have_value("")
    expect(clear).to_be_disabled()
    expect(visible).to_have_count(11)
    expect(page.locator("#matches")).to_have_text("11 of 11 customers")
    print("PASS keyboard search beyond page one, clear and return focus")


def signed_in(page, sign_in=login):
    sign_in(page)
    expect(page.locator("article")).to_have_count(9)
    if native and page.locator("#overview").is_visible():
        page.get_by_role("button", name="Customers", exact=True).click()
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
    assert not page.evaluate("localStorage.length || location.search")
    # The packaged panel keeps the page's half of the sign-in in this tab, see host/stay.js. Nothing else is stored.
    assert page.evaluate("Object.keys(sessionStorage)") == (["kahaf.session"] if native else [])
    if native:
        assert page.evaluate("Object.keys(JSON.parse(sessionStorage['kahaf.session']))") == ["csrf", "until"]
    print("PASS mobile directory search, Bengali, exact ID, phone, MAC, state and pagination")


def denied(page, message, old=None):
    expect(page.locator("#message")).to_contain_text(message)
    expect(page.locator("#login")).to_be_visible()
    assert not page.locator("article").count()
    if old is None:
        assert not page.context.cookies()
    elif native:  # The cookie can stay, but it opens nothing any more, even with its own CSRF value.
        assert page.evaluate("""async old => (await fetch('/api/customers', {method:'POST', body:'0', headers:
            {'Content-Type':'application/octet-stream', 'X-Kahaf-CSRF':old}})).status""", old) == 403


def overview_values(page):
    panel = page.locator("#overview")
    expect(panel).to_contain_text("Last updated")
    for label, count in (("All customers", 11), ("Active", 0), ("Grace", 0), ("Expired", 10),
                         ("Free", 1), ("Blocked", 0)):
        expect(panel.get_by_role("button", name=f"{count} {label}", exact=True)).to_be_visible()
    expect(panel.locator(".tile", has_text="Registered")).to_contain_text("1")
    rows = panel.locator("dl > div")
    # This process has no device names, board file or release file.
    for label in ("Management", "Customer network"):
        expect(rows.filter(has_text=label).locator("dd")).to_have_text("Not configured")
    expect(rows.filter(has_text="Internet (WAN)").locator("dd")).to_have_text(
        re.compile(" · " + re.escape(internet()) + "$") if internet() else "No internet line found")
    for label in ("Model", "System"):
        expect(rows.filter(has=page.get_by_text(label, exact=True)).locator("dd")).to_have_text("Unavailable")
    expect(rows.filter(has_text="Load (1, 5, 15 min)").locator("dd")).to_have_text(
        re.compile(r"^\d+\.\d\d · \d+\.\d\d · \d+\.\d\d$"))
    expect(rows.filter(has_text="Storage for records").locator("dd")).to_have_text(re.compile(r"used \(\d+%\)$"))
    for width in (320, 360, 768, 1280):
        page.set_viewport_size({"width": width, "height": 780})
        assert page.evaluate("document.documentElement.scrollWidth <= innerWidth"), width
    page.set_viewport_size({"width": 360, "height": 780})
    panel.get_by_role("button", name="1 Free", exact=True).click()
    expect(page.locator("#accountState")).to_be_focused()
    expect(page.locator("article:visible h2")).to_have_text(["Second"])
    print("PASS overview totals, unavailable values, phone and desktop widths and filtered directory")


def overview_polling(browser):
    """Fake browser time only. The worker keeps its own clock and session."""
    context = browser.new_context(ignore_https_errors=True, viewport={"width": 360, "height": 780})
    context.clock.install()  # One clock for both tabs.
    replies, flying = {}, {}

    def tab():
        page = context.new_page()
        calls = replies[page] = []
        page.on("response", lambda r: r.url.endswith("/api/status") and calls.append(r.status))
        waiting = flying[page] = set()
        page.on("request", lambda r: r.url.endswith("/api/status") and waiting.add(r))
        page.on("requestfinished", lambda r: waiting.discard(r))
        page.on("requestfailed", lambda r: waiting.discard(r))
        page.goto(url)
        login(page)
        expect(page.locator("#overview")).to_contain_text("Last updated")
        expect(page.locator("#more")).to_be_enabled()
        context.clock.pause_at(page.evaluate("Date.now() / 1000 + 1"))  # Seconds.
        return page

    def after(page, seconds, statuses):
        calls = replies[page]
        # The clock runs ahead of the network. Let earlier polls end first.
        until = time.monotonic() + 5
        while flying[page] and time.monotonic() < until:
            page.wait_for_timeout(50)
        assert not flying[page]
        calls.clear()
        context.clock.run_for(seconds * 1000)
        until = time.monotonic() + 5
        while len(calls) < len(statuses) and time.monotonic() < until:
            page.wait_for_timeout(50)
        page.wait_for_timeout(250)  # Then require that nothing else follows.
        assert calls == statuses, (calls, statuses)

    first = tab()
    after(first, 27, [])
    after(first, 3, [200])
    after(first, 30, [200])
    first.get_by_role("button", name="Customers", exact=True).click()
    after(first, 90, [])
    first.get_by_role("button", name="Overview", exact=True).click()
    after(first, 1, [200])
    visibility = """hidden => { Object.defineProperty(document, 'hidden', {value:hidden, configurable:true});
        document.dispatchEvent(new Event('visibilitychange')); }"""
    first.evaluate(visibility, True)
    after(first, 90, [])
    first.evaluate(visibility, False)
    after(first, 1, [200])
    context.route("**/api/status", lambda route: route.abort())
    context.clock.run_for(30000)
    expect(first.locator("#overview [role=status]")).to_have_text(
        "Could not refresh. The values below are from the last update.")
    expect(first.get_by_role("button", name="11 All customers", exact=True)).to_be_visible()
    context.unroute("**/api/status")
    first.get_by_role("button", name="Refresh", exact=True).click()
    expect(first.locator("#overview [role=status]")).to_have_text("Status updated.")

    # A newer sign-in ends the first session. Its next poll must not end the newer one.
    context.clock.resume()
    second = tab()
    after(first, 30, [403])
    expect(first.locator("#message")).to_have_text(
        "You were signed out. The session ended, or another device or tab signed in. Please sign in again.")
    expect(first.locator("#overview")).to_be_hidden()
    after(first, 90, [])
    second.get_by_role("button", name="Refresh", exact=True).click()
    expect(second.locator("#overview [role=status]")).to_have_text("Status updated.")
    # Polling does not postpone the browser deadline either.
    context.clock.run_for(900000)
    expect(second.locator("#overview")).to_be_visible()
    context.clock.run_for(900000)
    expect(second.locator("#message")).to_have_text("Session expired.")
    expect(second.locator("#overview")).to_be_hidden()
    after(second, 90, [])
    context.close()
    print("PASS overview polling, hidden tab, failure, replaced session and expiry")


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
            page.goto(url)
            signed_in(page, keyboard_sign_in)
            keyboard_directory(page)
            if native:
                assert page.evaluate("""async () => (await fetch('/api/customers', {
                    method:'POST', body:'0', headers:{'Content-Type':'application/octet-stream',
                    'X-Kahaf-CSRF':'0'.repeat(64)}})).status""") == 403
                assert page.evaluate("""async () => (await fetch('/api/status', {
                    method:'POST', body:'-', headers:{'Content-Type':'application/octet-stream'}})).status""") == 403
                page.reload()
                expect(page.locator("#login")).to_be_hidden()
                expect(page.locator("article")).to_have_count(9)
                page.locator("#exit").click()
                expect(page.locator("#login")).to_be_visible()
                signed_in(page)
            first.kill()
            first.wait(timeout=10)
            page.get_by_role("button", name="Devices · 1 / 2").click()
            denied(page,"service unavailable")
        with service():
            signed_in(page)
            old = page.evaluate("csrf")
            assert len(old) == 64
        with service():
            page.get_by_role("button", name="Devices · 1 / 2").click()
            denied(page,"sign in again",old)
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
            if native:
                login(page)
                overview_values(page)
                page.locator("#exit").click()
                expect(page.locator("#login")).to_be_visible()
                expect(page.locator("#views")).to_be_hidden()
                overview_polling(browser)
            else:
                expect(page.locator("#overview")).to_have_count(0)
        browser.close()
    assert panel.poll() is None
finally:
    panel.terminate()
    assert panel.wait(timeout=10)==0
assert hashlib.sha256((state / "billing.db").read_bytes()).digest()==digest
print("PASS Chrome CGI panel" if native else "PASS Chrome panel", "to native service, unavailable, stale session, reconnect, devices, logout and unchanged DB")
