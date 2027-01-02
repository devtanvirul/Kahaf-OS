"""Browser steps for the packaged billing panel. Synthetic records only.

Used by the namespace test and by the installed-package guest. Each step
starts and ends signed out, so the caller can stop or replace services
between steps.
"""
import base64
import hashlib
import os
import re
import shutil
import subprocess
import tempfile
import time
from contextlib import contextmanager
from pathlib import Path

from playwright.sync_api import expect

NAME = "রহিম উদ্দিন"
MAC = "02:AB:00:00:00:21"


@contextmanager
def chrome(pw, cert, sandbox=True):
    """Pin the lab certificate by key. Never disable TLS verification."""
    pub = subprocess.check_output(["openssl", "x509", "-in", cert, "-pubkey", "-noout"])
    der = subprocess.check_output(["openssl", "pkey", "-pubin", "-outform", "DER"], input=pub)
    pin = base64.b64encode(hashlib.sha256(der).digest()).decode()
    browser = pw.chromium.launch(executable_path=shutil.which("google-chrome"), chromium_sandbox=sandbox,
                                 args=["--ignore-certificate-errors-spki-list="+pin, "--no-proxy-server"])
    try:
        yield browser
    finally:
        browser.close()


def sign_in(page, origin, password, customers):
    page.goto(origin)
    page.locator("#password").fill(password)
    page.get_by_role("button", name="Sign in").click()
    overview = page.locator("#overview")
    expect(overview).to_contain_text("Last updated")
    expect(overview.get_by_role("button", name=f"{customers} All customers", exact=True)).to_be_visible()
    go(page, "Customers")
    expect(page.locator("#directory")).to_be_visible()
    expect(page.locator("article")).to_have_count(customers)
    expect(page.locator("#more")).to_be_hidden()
    expect(page.locator("footer a")).to_have_attribute("href", "https://devtanvirul.com/")


def from_luci(page, origin, password):
    """The owner follows the link of the setup page. LuCI has another scheme and
    port, so the browser calls this a visit from another site."""
    luci = "http://" + origin.removeprefix("https://").split(":")[0] + "/cgi-bin/luci"
    page.context.add_cookies([{"name": "sysauth_http", "value": "0" * 32, "url": luci}])
    page.route(luci, lambda route: route.fulfill(content_type="text/html", body=f"""
        <a href="{origin}/" target="_blank" rel="noreferrer noopener">panel</a>
        <a id="app" href="{origin}/app.js">file</a><iframe src="{origin}/"></iframe>"""))
    page.goto(luci)
    with page.context.expect_page() as opened:
        page.get_by_role("link", name="panel").click()
    panel = opened.value
    with panel.expect_response(origin + "/") as again:
        panel.reload()
    assert again.value.status == 200 and again.value.request.all_headers()["sec-fetch-site"] == "cross-site"
    expect(panel.locator("#login")).to_be_visible()
    sign_in(panel, origin, password, 0)
    sign_out_beside(panel)
    panel.close()
    # Only the page itself opens from outside: no frame and no other file.
    assert not any(frame.locator("#login").count() for frame in page.frames[1:])
    with page.expect_response(origin + "/app.js") as refused:
        page.locator("#app").click()
    assert refused.value.status == 400
    page.context.clear_cookies()


def sign_out_beside(page):
    """Sign out while the browser also holds the cookie of LuCI."""
    page.locator("#exit").click()
    expect(page.locator("#login")).to_be_visible()
    assert [one["name"] for one in page.context.cookies()] == ["sysauth_http"]


def go(page, name):
    """Open a page as an owner would. On a phone some pages are behind More."""
    expect(page.locator("#exit")).to_be_visible()
    fold(page)
    tab = page.locator("#views, #dock").get_by_role("button", name=name, exact=True)
    if not tab.count():
        page.get_by_role("button", name="More", exact=True).click()
    tab.click()


def fold(page):
    """The sheet of a customer lies over the page. Whoever wants the page closes it first."""
    sheet = page.locator(".sheet:not([hidden])")
    if sheet.count():
        sheet.locator(".sheet-close").click()
        expect(sheet).to_have_count(0)


def unfold(card):
    """Everything of a customer but the line in the list is in its sheet. The read-only panel has no sheet."""
    expect(card).to_have_count(1)
    if card.locator(".sheet[hidden]").count():
        card.locator(".open").click()
        expect(card.locator(".sheet")).to_be_visible()
    return card


def manage(card, name):
    """The rare actions of a customer are in its sheet, behind Manage."""
    unfold(card)
    if card.get_by_role("button", name="Manage").get_attribute("aria-expanded") == "false":
        card.get_by_role("button", name="Manage").click()
    card.get_by_role("button", name=name).click()


def sign_out(page):
    fold(page)
    page.locator("#exit").click()
    expect(page.locator("#login")).to_be_visible()
    assert not page.context.cookies() and not page.locator("article").count()


def confirm(page):
    dialog = page.locator("dialog")
    dialog.get_by_role("button", name="Review details").click()
    dialog.get_by_role("button", name="Confirm", exact=True).click()
    expect(dialog).to_have_count(0)


def clock(page, origin, password):
    """Before the router has the time: reads work, new records do not."""
    sign_in(page, origin, password, 0)
    warning = page.locator("#clock")
    expect(warning).to_contain_text("router clock is not set yet")
    warning.get_by_role("button", name="Check again").click()
    expect(warning.get_by_role("button", name="Check again")).to_be_enabled()
    expect(warning).to_contain_text("New payments and changes are paused")
    fold(page)
    page.get_by_role("button", name="Add customer").click()
    dialog = page.locator("dialog")
    dialog.get_by_label("Full name").fill(NAME)
    dialog.get_by_role("button", name="Review details").click()
    expect(dialog).to_contain_text("Nothing was saved. The router clock is not reliable yet.")
    expect(dialog.get_by_role("button", name="Confirm", exact=True)).to_have_count(0)
    dialog.get_by_role("button", name="Close").click()
    go(page, "Billing")
    page.get_by_role("button", name="Billing portal").click()
    dialog.get_by_role("button", name="Save", exact=True).click()
    expect(dialog).to_contain_text("The router clock is not reliable yet.")
    dialog.get_by_role("button", name="Close").click()
    expect(page.locator(".receipts")).to_contain_text("No matching receipts.")
    expect(page.locator("article")).to_have_count(0)
    assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
    sign_out(page)
    print("PASS untrusted clock: refused changes, clear notice and working reads")


def write(page, origin, password):
    """Create an account, bind a device, save rates and record a payment."""
    sign_in(page, origin, password, 0)
    expect(page.locator("#clock")).to_be_hidden()
    scope = page.locator("#scope")
    expect(scope).to_contain_text("Internet access is not enforced.")
    expect(scope).to_contain_text("Speed limits are saved but not enforced.")
    scope.locator("summary").click()
    expect(scope).to_contain_text("not registered here then loses internet at once")
    expect(page.locator("#traffic")).to_contain_text("Data usage collection is not running.")
    expect(page.locator("#traffic")).not_to_contain_text("Earlier records")
    # Nothing that this package cannot do is offered as a working control.
    for absent in ("Backup", "Compare backups", "Data usage"):
        expect(page.get_by_role("button", name=absent, exact=True)).to_have_count(0)
    status = """async route => (await fetch('/api/' + route, {method:'POST', body:'01',
        headers:{'Content-Type':'application/octet-stream'}})).status"""
    for route in ("ledger-stage", "pair-review", "change", "setup"):
        assert page.evaluate(status, route) == 400, route
    fold(page)
    page.get_by_role("button", name="Add customer").click()
    dialog = page.locator("dialog")
    dialog.get_by_label("Full name").fill(NAME)
    dialog.get_by_label("Phone (optional)").fill("01700000000")
    dialog.get_by_label("Device limit").fill("2")
    confirm(page)
    card = page.locator("article")
    expect(card).to_have_count(1)
    expect(card.locator("h2")).to_have_text(NAME)
    expect(card).to_contain_text("Active")
    manage(card, "Add device")
    dialog.get_by_label("New MAC address").fill(MAC)
    confirm(page)
    unfold(card).get_by_role("button", name="Devices · 1 / 2").click()
    expect(card.locator("code")).to_have_text(MAC)
    expect(card.get_by_text("View usage")).to_have_count(0)
    manage(card, "Speed limits")
    expect(dialog).to_contain_text("Limits take effect while access enforcement is on")
    dialog.get_by_label("Download", exact=True).select_option("20")
    confirm(page)
    unfold(card).get_by_role("button", name="Billing history", exact=True).click()
    card.get_by_label("Amount", exact=True).fill("1000")
    card.get_by_label("Payment method").select_option("bKash")
    card.get_by_label("Reference").fill("TEST-1")
    card.get_by_role("button", name="Review payment", exact=True).click()
    card.get_by_role("button", name="Confirm", exact=True).click()
    expect(page.locator("#message")).to_contain_text("Payment saved")
    expect(card.locator(".billing")).to_contain_text("৳1,000 · Months added 2")
    assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
    box = open_backups(page)
    # The automatic copy of the day may be there already.
    expect(box).to_contain_text(re.compile("No backups yet\\.|Automatic, newer"))
    expect(box.get_by_role("button", name="Review backup 1")).to_have_count(0)
    box.get_by_role("button", name="Create backup").click()
    expect(box).to_contain_text("Backup saved.")
    expect(box.get_by_role("button", name="Review backup 1")).to_be_visible()
    assert box.evaluate("el => el.scrollWidth <= el.clientWidth")
    box.get_by_role("button", name="Close").click()
    sign_out(page)
    # The reports exist now, but never without a session.
    for route in ("usage", "usage-status", "access-status"):
        assert page.evaluate(status, route) == 403, route
    print("PASS packaged writer: customer, device, rates and payment")


def signed_out(page, origin, password):
    """Whoever is sent back to the sign-in page reads why. A newer sign-in in the same browser goes on."""
    ended = "You were signed out. The session ended, or another device or tab signed in. Please sign in again."
    message = page.locator("#message")
    page.goto(origin)
    page.locator("#password").fill(password[::-1])
    page.get_by_role("button", name="Sign in").click()
    expect(message).to_have_text("Password not accepted.")
    with page.context.browser.new_context(viewport=page.viewport_size) as context:
        first, second = context.new_page(), context.new_page()
        for tab in (first, second):
            sign_in(tab, origin, password, 1)
        # Its live speeds ask every few seconds, so the older tab notices by itself.
        expect(first.locator("#login")).to_be_visible()
        expect(first.locator("#message")).to_have_text(ended)
        go(second, "Billing")
        expect(second.locator(".receipts")).to_contain_text("KH-001 · #")
        # Another browser. The form that cannot open does not replace the reason.
        second.route("**/api/live", lambda route: route.abort())
        go(second, "Customers")
        second.wait_for_load_state("networkidle")
        sign_in(page, origin, password, 1)
        manage(second.locator("article"), "Edit profile")
        expect(second.locator("#login")).to_be_visible()
        expect(second.locator("#message")).to_have_text(ended)
        sign_out(page)

    answer = lambda status: lambda route: route.fulfill(status=status, content_type="application/json", body="{}")
    sign_in(page, origin, password, 1)
    card, dialog = page.locator("article"), page.locator("dialog")
    page.route("**/api/profile", lambda route: route.abort())
    manage(card, "Edit profile")
    expect(message).to_have_text("No answer from the router. Check the connection and try again.")
    page.unroute("**/api/profile")
    manage(card, "Edit profile")
    dialog.get_by_role("button", name="Review details").click()
    page.route("**/api/customer-confirm", answer(403))
    dialog.get_by_role("button", name="Confirm", exact=True).click()
    expect(message).to_have_text(ended + " Nothing was saved.")
    page.unroute("**/api/customer-confirm")
    sign_in(page, origin, password, 1)
    page.route("**/api/billing", answer(503))
    unfold(card).get_by_role("button", name="Billing history", exact=True).click()
    expect(message).to_have_text("You were signed out. Admin service unavailable. Please sign in when it returns.")
    page.unroute("**/api/billing")
    sign_in(page, origin, password, 1)
    sign_out(page)
    print("PASS every sign-out with its reason, two tabs of one browser, wrong password and no answer")


def stay(page, origin, password):
    """A reload keeps the sign-in of this tab. It ends without use, on sign-out and for anybody else."""
    context = page.context.browser.new_context(viewport=page.viewport_size)
    page = context.new_page()
    page.clock.install()
    sign_in(page, origin, password, 1)
    for _ in range(2):
        page.reload()
        expect(page.locator("#login")).to_be_hidden()
        go(page, "Customers")
        expect(page.locator("article h2")).to_have_text(NAME)
    # The tab holds only its half. Without the cookie it opens nothing.
    assert page.evaluate("Object.keys(sessionStorage).join()") == "kahaf.session"
    assert page.evaluate("Object.keys(JSON.parse(sessionStorage['kahaf.session'])).join()") == "csrf,until"
    assert not page.evaluate("document.cookie") and password not in page.evaluate("sessionStorage['kahaf.session']")
    kept, cookies = page.evaluate("sessionStorage['kahaf.session']"), page.context.cookies()
    page.goto("about:blank")  # An open page keeps asking and would notice by itself first.
    page.context.clear_cookies()
    page.goto(origin)
    expect(page.locator("#message")).to_contain_text("You were signed out.")
    expect(page.locator("#login")).to_be_visible()
    assert not page.locator("article").count() and not page.evaluate("sessionStorage.length")
    # Another tab has the cookie only. It asks for the password too.
    page.context.add_cookies(cookies)
    other = context.new_page()
    other.goto(origin)
    expect(other.locator("#login")).to_be_visible()
    other.close()
    # Use postpones the end, the page's own refreshes do not.
    page.evaluate("kept => sessionStorage.setItem('kahaf.session', kept)", kept)
    page.reload()
    go(page, "Customers")
    expect(page.locator("article")).to_have_count(1)
    page.clock.fast_forward(20 * 60000)
    page.locator("#find").press("a")
    page.locator("#find").press("Backspace")
    page.clock.fast_forward(20 * 60000)
    expect(page.locator("#login")).to_be_hidden()
    with page.expect_response("**/api/logout") as ended:
        page.clock.fast_forward(11 * 60000)
    assert ended.value.status == 200
    expect(page.locator("#message")).to_have_text("Session expired.")
    # An old copy opens nothing any more, neither after its time nor before.
    # The page clock may have missed one of the steps above, and gets it with the
    # next document. So the time of the copy is taken from a fresh one.
    page.reload()
    expect(page.locator("#login")).to_be_visible()
    page.context.add_cookies(cookies)
    page.evaluate("""kept => sessionStorage.setItem('kahaf.session',
        JSON.stringify({csrf:JSON.parse(kept).csrf, until:Date.now() + 60000}))""", kept)
    before = page.evaluate("[Date.now(), sessionStorage['kahaf.session']]"), time.time()
    page.reload()
    try:
        expect(page.locator("#message")).to_contain_text("You were signed out.")
    except AssertionError:
        # Failed twice on a hosted machine, as if a minute had passed. See STAY-CLOCK in BUGS.md.
        print("Page clock and system clock:", before, page.evaluate("Date.now()"), time.time(), flush=True)
        raise
    for broken in ("{", "null", "{}", '{"csrf":"x","until":1}'):
        page.evaluate("text => sessionStorage.setItem('kahaf.session', text)", broken)
        page.reload()
        expect(page.locator("#login")).to_be_visible()
    sign_in(page, origin, password, 1)
    sign_out(page)
    assert not page.evaluate("sessionStorage.length")
    page.reload()
    expect(page.locator("#login")).to_be_visible()
    context.close()
    print("PASS reload keeps the sign-in of a tab, unused and copied ones end")


def trusted(page, origin, password):
    """A device that the owner trusts asks for no password, until its owner signs out."""
    context = page.context.browser.new_context(viewport=page.viewport_size)
    page = context.new_page()
    page.clock.install()
    page.goto(origin)
    box, go_on = page.get_by_label("Stay signed in on this device"), page.get_by_role("button", name="Continue without password")
    expect(box).not_to_be_checked()
    expect(go_on).to_be_hidden()
    assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
    box.check()
    with page.expect_response("**/api/stay") as given:
        page.locator("#password").fill(password)
        page.get_by_role("button", name="Sign in").click()
    assert given.value.status == 200
    page.wait_for_function("localStorage['kahaf.device'] === '1'")
    key = next(one for one in context.cookies(origin + "/api/resume") if one["name"] == "__Secure-kahaf-stay")
    assert key["httpOnly"] and key["secure"] and key["sameSite"] == "Strict" and key["path"] == "/api/resume"
    assert 29 * 86400 < key["expires"] - time.time() <= 30 * 86400 and not page.evaluate("document.cookie")
    # A new tab, and one that was put away for a while.
    page.close()
    page = context.new_page()
    box, go_on = page.get_by_label("Stay signed in on this device"), page.get_by_role("button", name="Continue without password")
    page.clock.install()
    page.goto(origin)
    expect(page.locator("#overview")).to_contain_text("Last updated")
    expect(page.locator("#login")).to_be_hidden()
    changed = next(one for one in context.cookies(origin + "/api/resume") if one["name"] == key["name"])
    assert changed["value"] != key["value"]
    with page.expect_response("**/api/logout"):
        page.clock.fast_forward(31 * 60000)
    expect(page.locator("#message")).to_have_text("Session expired.")
    if os.environ.get("KAHAF_SHOTS"):
        page.screenshot(path=os.environ["KAHAF_SHOTS"] + "-signin.png")
    go_on.click()
    expect(page.locator("#overview")).to_contain_text("Last updated")
    # The owner looks at the phone again after a break.
    with page.expect_response("**/api/logout"):
        page.clock.fast_forward(31 * 60000)
    page.evaluate("document.dispatchEvent(new Event('visibilitychange'))")
    expect(page.locator("#overview")).to_contain_text("Last updated")
    # No key, or one that somebody changed.
    context.add_cookies([{**changed, "value":changed["value"][:-1] + ("0" if changed["value"][-1] != "0" else "1")}])
    page.evaluate("sessionStorage.clear()")
    page.reload()
    expect(page.locator("#message")).to_have_text("Please sign in with the password again.")
    expect(go_on).to_be_hidden()
    assert page.evaluate("localStorage.length") == 0
    # Signing out ends it, also for a new tab.
    box.check()
    with page.expect_response("**/api/stay"):
        page.locator("#password").fill(password)
        page.get_by_role("button", name="Sign in").click()
    page.wait_for_function("localStorage['kahaf.device'] === '1'")
    expect(page.locator("#overview")).to_contain_text("Last updated")
    page.locator("#exit").click()
    expect(page.locator("#login")).to_be_visible()
    expect(go_on).to_be_hidden()
    page.wait_for_function("localStorage.length === 0")
    assert not context.cookies(origin + "/api/resume")
    page.reload()
    expect(page.locator("#login")).to_be_visible()
    context.close()
    print("PASS a trusted device needs no password, until it signs out, loses its key or the key is changed")


def typed(page, origin, password):
    """Numbers as people type them, the wrong field by its name, and a review that ends before its approval."""
    page.clock.install()
    sign_in(page, origin, password, 1)
    expect(page.locator("#accountState option").first).to_have_text("All states (1)")
    card, box = page.locator("article"), page.locator("dialog")
    review, status = box.get_by_role("button", name="Review details"), box.get_by_role("status")
    confirmed = box.get_by_role("button", name="Confirm", exact=True)
    fold(page)
    page.get_by_role("button", name="Add customer").click()
    good = {"Full name":" " + NAME + " ", "Phone (optional)":"০১৭১১\u00a0১২৩৪৫৬", "Device limit":" ২", "Monthly fee":"১,০০০ ",
            "Paid through":"2030-01-31", "Grace days":"\u00a0৭"}
    for label, wrong, text in (("Full name", " ", "enter a name"), ("Full name", "a" * 53, "too long. Remove 3 letters"),
                               ("Full name", "ক" * 43, "too long. Remove 1 letter or more"), ("Phone (optional)", "01711, 2", "use only"),
                               ("Phone (optional)", "1" * 25, "The most is 24"), ("Device limit", "1000", "from 0 to 999"),
                               ("Device limit", "", "from 0 to 999"), ("Monthly fee", "10,00", "whole taka"), ("Monthly fee", "500.50", "whole taka"),
                               ("Paid through", "", "choose a date"), ("Grace days", "-2", "or -1 for unlimited")):
        for name, value in good.items():
            box.get_by_label(name).fill(wrong if name == label else value)
        review.click()
        expect(status).to_contain_text(label.split(" (")[0] + ": ")
        expect(status).to_contain_text(text)
        expect(confirmed).to_have_count(0)
    for name, value in good.items():
        box.get_by_label(name).fill(value)
    # The last day of grace instead of the number. Each one follows the other, and the paid through date.
    days, last = box.get_by_label("Grace days"), box.get_by_label("last day of grace")
    expect(last).to_have_value("2030-02-07")
    last.fill("2030-03-01")
    expect(days).to_have_value("29")
    box.get_by_label("Paid through").fill("2030-02-28")
    expect(last).to_have_value("2030-03-29")
    last.fill("2030-02-27")
    review.click()
    expect(status).to_have_text("Last day of grace: choose the paid through date or a later one.")
    last.fill("2030-02-28")
    expect(days).to_have_value("0")
    days.fill("-1")
    expect(last).to_have_value("")
    box.get_by_label("Monthly fee").fill("0")
    expect(last).to_be_disabled()
    for name, value in good.items():
        box.get_by_label(name).fill(value)
    review.click()
    expect(status).to_contain_text(NAME + " · 01711 123456 · Devices 2 · ৳1,000 · 2030-01-31 · Grace 7 days, until 2030-02-07")
    # An approval is good for a minute. The button is gone before that.
    page.clock.fast_forward(56000)
    expect(status).to_have_text("Review expired. Review again.")
    expect(confirmed).to_have_count(0)
    expect(box.get_by_label("Full name")).to_have_value(good["Full name"])
    review.click()
    page.route("**/api/customer-confirm", lambda route: route.fulfill(status=400, content_type="application/json", body="{}"))
    confirmed.click()
    expect(status).to_contain_text("Nothing was saved.")
    expect(box.get_by_label("Full name")).to_have_value(good["Full name"])
    expect(box.get_by_label("Full name")).to_be_enabled()
    page.unroute("**/api/customer-confirm")
    page.route("**/api/customer-review", lambda route: route.fulfill(status=507, content_type="application/json", body="{}"))
    review.click()
    expect(status).to_have_text("Nothing was saved. The storage of the router is full. Delete old data on the Database page first.")
    page.unroute("**/api/customer-review")
    assert box.evaluate("el => el.scrollWidth <= el.clientWidth")
    box.get_by_role("button", name="Close").click()
    manage(card, "Plan and access")
    box.get_by_label("Monthly fee").fill("২,০০০")
    review.click()
    expect(status).to_contain_text("Fee ৳500 → ৳2,000")
    box.get_by_role("button", name="Close").click()
    manage(card, "Speed limits")
    box.get_by_label("Upload", exact=True).select_option("custom")
    box.get_by_label("Upload · Custom Mbps").fill("0")
    review.click()
    expect(status).to_contain_text("Upload: enter 1 to 9999")
    box.get_by_label("Upload · Custom Mbps").fill(" ১,২০০")
    review.click()
    expect(status).to_contain_text("Upload 1200 Mbps")
    box.get_by_role("button", name="Close").click()
    unfold(card).get_by_role("button", name="Billing history", exact=True).click()
    amount, note = card.get_by_label("Amount", exact=True), card.locator(".quote [role=status]")
    for value, text in (("1,00", "Amount: enter whole taka"), ("60500", "more than 120 months"), ("১,০০,০০০", "120 months are ৳"),
                        (" ১,৫০০\u00a0", "Payment · ৳1,500")):
        amount.fill(value)
        card.get_by_role("button", name="Review payment", exact=True).click()
        expect(note).to_contain_text(text)
    sign_out(page)
    print("PASS typed numbers and phones, named fields, the limit of 120 months and an ended review")


def menu(page, origin, password):
    """The menu of a phone keeps the focus, leads to the backups, and a cancelled file picker leaves them open."""
    sign_in(page, origin, password, 1)
    more, views = page.get_by_role("button", name="More", exact=True), page.locator("#views")
    more.click()
    for _ in range(2 * views.locator("button").count()):
        page.keyboard.press("Tab")
        assert page.evaluate("document.activeElement === document.body || document.querySelector('#views').contains(document.activeElement)")
    page.keyboard.press("Escape")
    expect(views).to_be_hidden()
    expect(more).to_be_focused()
    more.click()
    views.get_by_role("button", name="Backups", exact=True).click()
    box = page.locator("dialog")
    expect(box.get_by_role("button", name="Review backup 1")).to_be_visible()
    expect(views).to_be_hidden()
    box.get_by_role("button", name="Import file").click()
    box.get_by_label("File passphrase").fill(PASSPHRASE)
    box.get_by_label("Backup file").evaluate("el => el.dispatchEvent(new Event('cancel', {bubbles:true}))")
    expect(box.get_by_label("File passphrase")).to_have_value(PASSPHRASE)
    page.keyboard.press("Escape")
    expect(box).to_have_count(0)
    go(page, "Customers")
    # A window that becomes wide shows the menu beside a page that works.
    size = page.viewport_size
    more.click()
    page.set_viewport_size({"width": 1280, "height": 800})
    fold(page)
    page.get_by_role("button", name="Add customer").click()
    box.get_by_role("button", name="Close").click()
    page.set_viewport_size(size)
    sign_out(page)
    print("PASS phone menu with focus, backups entry and a cancelled file picker")


def crowd(page, origin, password):
    """More customers than one page: a new one is shown at once, counted at once, and found by any way to write its phone."""
    page.goto(origin)
    page.locator("#password").fill(password)
    page.get_by_role("button", name="Sign in").click()
    total = page.locator("#overview .tile", has_text="All customers").locator("b")
    expect(total).to_have_text(re.compile(r"^\d+$"))
    before = int(total.text_content())
    go(page, "Customers")
    expect(page.locator("#cards > article")).to_have_count(9)
    # Nine cards say nothing about the number of all customers in a state.
    assert not any("(" in text for text in page.locator("#accountState option").all_text_contents())
    page.locator("#accountState").select_option("Blocked")
    expect(page.locator("#matches")).to_have_text("1 customer found")
    fold(page)
    page.get_by_role("button", name="Add customer").click()
    box = page.locator("dialog")
    box.get_by_label("Full name").fill("Crowd Lab")
    box.get_by_label("Phone (optional)").fill("+880 1511-987 654")
    confirm(page)
    expect(page.locator("#message")).to_have_text("KH-1301 · Saved")
    fresh = page.locator("article", has_text="Crowd Lab")
    expect(fresh).to_be_in_viewport()
    expect(page.locator("#accountState")).to_have_value("")
    go(page, "Overview")
    expect(total).to_have_text(str(before + 1), timeout=5000)
    sign_out(page)
    page.locator("#password").fill(password)
    page.get_by_role("button", name="Sign in").click()
    go(page, "Customers")
    expect(page.locator("#more")).to_be_enabled()
    seen = page.locator("#cards > article:visible h2")
    for query in ("01511987654", "01511-987654", "০১৫১১৯৮৭৬৫৪", "+8801511 987", "crowd lab"):
        page.locator("#find").fill(query)
        expect(seen).to_have_text(["Crowd Lab"])
        expect(page.locator("#matches")).to_have_text("1 customer found")
        page.locator("#find").fill("")
        expect(seen).not_to_have_count(1)
    page.locator("#find").fill("KH-1")
    expect(page.locator("#cards > article:visible h2", has_text=NAME)).to_have_count(1)
    page.locator("#find").fill("")
    collect(page)
    approve_new(page)
    sign_out(page)
    print("PASS new customer beyond the first page: shown, counted and found by phone")


def collect(page):
    """From the Billing page to the payment form of a customer whose card is not loaded."""
    go(page, "Billing")
    page.get_by_role("button", name="Collect bill").click()
    picker = page.get_by_role("dialog", name="Collect bill")
    expect(picker.get_by_role("status")).to_contain_text("Due now.")
    assert all(re.search("Expired|Grace", text) for text in picker.locator(".picker-list button").all_text_contents())
    # The first customer looks like the others. It once wore the colour of the main button.
    page.wait_for_function("document.querySelectorAll('.picker-list button').length > 1")
    looks = picker.locator(".picker-list button").evaluate_all("all => all.map(el => getComputedStyle(el).backgroundColor)")
    assert len(set(looks)) == 1, looks
    picker.get_by_label("Customer").fill("load 1235")
    picker.get_by_role("button", name="Load 1235").click()
    card = page.locator("#cards > article:visible")
    expect(card).to_have_count(1)
    amount = card.get_by_label("Amount", exact=True)
    expect(amount).to_be_focused()
    expect(amount).to_be_in_viewport()
    amount.fill("500")
    # The router refuses. Nothing was written, so the owner stays signed in and may try again.
    page.route("**/api/confirm", lambda route: route.fulfill(status=400, content_type="application/json", body="{}"))
    card.get_by_role("button", name="Review payment", exact=True).click()
    card.get_by_role("button", name="Confirm", exact=True).click()
    expect(card.locator(".quote").get_by_role("status")).to_contain_text("The payment was not saved.")
    expect(page.locator("#login")).to_be_hidden()
    expect(amount).to_be_enabled()
    page.unroute("**/api/confirm")
    card.get_by_role("button", name="Pay", exact=True).click()
    expect(amount).to_be_focused()
    expect(amount).to_have_value("")
    amount.fill("500")
    card.get_by_role("button", name="Review payment", exact=True).click()
    card.get_by_role("button", name="Confirm", exact=True).click()
    expect(page.locator("#message")).to_contain_text("Payment saved")
    expect(card.locator(".billing")).to_contain_text("৳500")
    assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
    # A free plan has nothing to collect.
    fold(page)
    expect(page.locator("#billing")).to_be_visible()  # Back to where the customer was opened.
    go(page, "Customers")
    page.locator("#find").fill("KH-1261")
    expect(card.locator("h2")).to_have_count(1)
    expect(card).to_contain_text("Free")
    expect(card.get_by_role("button", name="Pay", exact=True)).to_have_count(0)
    page.locator("#find").fill("")
    print("PASS collect a bill: due customers, search, payment form, refusal without a sign-out")


def approve_new(page):
    """A device without a customer: first the customer, then the device, each with its own confirmation."""
    go(page, "Devices")
    page.get_by_role("button", name="Approve Rahim-Phone").click()
    page.get_by_role("dialog", name="Approve device").get_by_role("button", name="New customer").click()
    box = page.locator("dialog")
    expect(box).to_contain_text("First the customer, then the device 00:11:22:33:44:52.")
    box.get_by_label("Full name").fill("Rahim Lab")
    box.get_by_role("button", name="Review details").click()
    box.get_by_role("button", name="Confirm", exact=True).click()
    expect(box.get_by_label("New MAC address")).to_have_value("00:11:22:33:44:52")
    confirm(page)
    expect(page.locator("#message")).to_contain_text("Saved")
    expect(page.locator("article", has_text="Rahim Lab")).to_contain_text("Devices · 1 / ")
    # The same from the form itself, as in the approved design.
    fold(page)
    go(page, "Customers")
    page.get_by_role("button", name="Add customer").click()
    box.get_by_label("Full name").fill("Karim Lab")
    first = box.get_by_label("Device MAC address (optional)")
    first.fill("0011223344")
    box.get_by_role("button", name="Review details").click()
    expect(box).to_contain_text("Check the MAC address.")
    first.fill("001122334477")
    expect(first).to_have_value("00:11:22:33:44:77")
    box.get_by_role("button", name="Review details").click()
    expect(box).to_contain_text("then device 00:11:22:33:44:77")
    box.get_by_role("button", name="Confirm", exact=True).click()
    expect(box.get_by_label("New MAC address")).to_have_value("00:11:22:33:44:77")
    confirm(page)
    expect(page.locator("article", has_text="Karim Lab")).to_contain_text("Devices · 1 / ")
    print("PASS approve a device for a new customer")


def open_backups(page):
    go(page, "Billing")
    page.locator("#billing").get_by_role("button", name="Backups", exact=True).click()
    box = page.locator("dialog")
    expect(box.get_by_role("button", name="Create backup")).to_be_enabled()
    return box


def delete_copies(page, box):
    """One copy after a second click, a cancelled one stays, and all others at once from the Database page."""
    box.get_by_role("button", name="Delete imported file").click()
    expect(box).to_contain_text("is deleted for good. Your live records do not change.")
    box.get_by_role("button", name="Cancel", exact=True).click()
    expect(box.get_by_role("button", name="Review imported file")).to_be_visible()
    box.get_by_role("button", name="Delete imported file").click()
    box.locator("section .danger").click()
    expect(box.get_by_role("status")).to_have_text("Copy deleted.")
    expect(box.get_by_role("button", name="Review imported file")).to_have_count(0)


def database(page):
    """Storage, copies and every way to clear records in one place."""
    go(page, "Database")
    section = page.locator("#database")
    expect(section).to_contain_text(re.compile(r"[0-9.]+ [KMGT]?B of [0-9.]+ [KMGT]?B used, [0-9.]+ [KMGT]?B free"))
    expect(section).to_contain_text(re.compile(r"[1-7] cop(y|ies) · [0-9.]+ KB"))
    assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
    box = page.locator("dialog")
    for button, title in (("Delete receipts by date", "Delete receipts by date"), ("Delete usage by date", "Delete data usage by date")):
        section.get_by_role("button", name=button).click()
        expect(box.get_by_role("heading", name=title)).to_be_visible()
        box.get_by_role("button", name="Close").click()
    section.get_by_role("button", name="Select customers to delete").click()
    tools = page.locator("#directory .receipt-tools")
    tools.get_by_role("button", name="Stop selecting").click()
    go(page, "Database")
    section.get_by_role("button", name="Limit the history").click()
    expect(page.locator("#system")).to_be_visible()
    go(page, "Database")
    section.get_by_role("button", name="Manage backups").click()
    expect(box.get_by_role("button", name="Create backup")).to_be_enabled()
    if not box.get_by_role("button", name="Delete all copies").count():
        box.get_by_role("button", name="Create backup").click()
        expect(box.get_by_role("status")).to_have_text("Backup saved.")
    box.get_by_role("button", name="Delete all copies").click()
    box.locator("section .danger").click()
    expect(box).to_contain_text("No backups yet.")
    expect(box.get_by_role("status")).to_have_text("Copies deleted.")
    expect(section).to_contain_text("No backups yet.")
    # A copy that moved meanwhile is refused.
    answer = page.evaluate("""async () => (await fetch('/api/ledger-delete', {method:'POST', body:'010000000000000001',
        headers:{'Content-Type':'application/octet-stream', 'X-Kahaf-CSRF':csrf}})).status""")
    assert answer == 400, answer
    box.get_by_role("button", name="Create backup").click()
    expect(box.get_by_role("button", name="Delete backup 1")).to_be_visible()
    box.get_by_role("button", name="Close").click()
    go(page, "Customers")
    print("PASS Database page: storage, copies deleted one by one and together, other cleanups")


def restore(page, origin, password, label, ledger, status):
    """Cancel once, restore, then require a new sign-in and the copied records."""
    box = open_backups(page)
    for action in ("Cancel restore", "Restore this copy"):
        box.get_by_role("button", name="Review " + label).click()
        expect(box).to_contain_text("Restoring replaces the live records")
        box.get_by_role("button", name=action).click()
        if action == "Cancel restore":
            expect(box.get_by_role("button", name="Restore this copy")).to_have_count(0)
            expect(box.get_by_role("button", name="Create backup")).to_be_enabled()
    expect(page.locator("#message")).to_have_text("Records restored. Sign in again.")
    expect(page.locator("#login")).to_be_visible()
    sign_in(page, origin, password, 1)
    card = page.locator("article")
    unfold(card).get_by_role("button", name="Billing history", exact=True).click()
    expect(card.locator(".billing")).to_contain_text(ledger)
    go(page, "Billing")
    expect(page.locator(".receipt small")).to_contain_text(status)


def reverse(page, origin, password):
    """Require committed records after a killed writer, then undo the payment."""
    sign_in(page, origin, password, 1)
    card = page.locator("article")
    expect(card.locator("h2")).to_have_text(NAME)
    manage(card, "Speed limits")
    expect(page.locator("dialog").get_by_label("Download", exact=True)).to_have_value("20")
    page.locator("dialog").get_by_role("button", name="Close").click()
    unfold(card).get_by_role("button", name="Billing history", exact=True).click()
    expect(card.locator(".billing")).to_contain_text("Payment · #1")
    card.get_by_label("Transactions").select_option("undo")
    card.get_by_role("button", name="Review payment", exact=True).click()
    card.get_by_role("button", name="Confirm", exact=True).click()
    expect(page.locator("#message")).to_contain_text("Receipt #2")
    go(page, "Billing")
    receipts = page.locator(".receipts")
    expect(receipts).to_contain_text("Reversed")
    expect(receipts).to_contain_text("bKash · TEST-1")
    expect(receipts).to_contain_text("Collected this month ৳0")
    restore(page, origin, password, "backup 1", "Payment · #1", "Recorded")
    restore(page, origin, password, "before last restore", "Reversal · #2", "Reversed")
    sign_out(page)
    print("PASS backup restore, sign-out and return to the replaced records")
    print("PASS packaged writer: retained records, reversal and receipt history")


PASSPHRASE = "নিরাপদ copy passphrase"


def transfer(page, origin, password):
    """Download a backup, reject altered files, then import and restore it."""
    sign_in(page, origin, password, 1)
    box = open_backups(page)
    box.get_by_role("button", name="Download backup 1").click()
    start = box.get_by_role("button", name="Download encrypted file")
    first, again = box.get_by_label("File passphrase"), box.get_by_label("Repeat passphrase")
    first.fill("too short")
    start.click()
    expect(box.get_by_role("status")).to_have_text("Use at least 12 characters.")
    first.fill(PASSPHRASE)
    start.click()
    expect(box.get_by_role("status")).to_have_text("The passphrases do not match.")
    again.fill(PASSPHRASE)
    with page.expect_download() as saved:
        start.click()
    assert saved.value.suggested_filename.endswith(".kahaf")
    good = Path(saved.value.path()).read_bytes()
    expect(box.get_by_role("status")).to_contain_text("File ready")
    expect(box.get_by_label("File passphrase")).to_have_count(0)
    assert good.startswith(b"KAHAFBK\x01") and b"SQLite" not in good and b"CREATE" not in good
    assert len(good) > 40 + 4112 and PASSPHRASE.encode() not in good

    # Slow the parts down so that Stop is reached during the download.
    page.route("**/api/backup-read", lambda route: (time.sleep(.3), route.continue_()))
    box.get_by_role("button", name="Download backup 1").click()
    first.fill(PASSPHRASE)
    again.fill(PASSPHRASE)
    start.click()
    box.get_by_role("button", name="Stop").click()
    expect(box.get_by_role("status")).to_have_text("Download stopped.")
    page.unroute("**/api/backup-read")

    def attempt(data, passphrase, message, replace=False):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "copy.kahaf"
            path.write_bytes(data)
            box.get_by_role("button", name="Import file").click()
            box.get_by_label("Backup file").set_input_files(path)
            box.get_by_label("File passphrase").fill(passphrase)
            if replace:
                box.get_by_role("button", name="Check and import").click()
                expect(box.get_by_role("status")).to_contain_text("Confirm that the earlier imported copy")
                box.get_by_label("Replace the imported copy").check()
            box.get_by_role("button", name="Check and import").click()
            expect(box.get_by_role("status")).to_contain_text(message)
            expect(box.get_by_role("button", name="Import file")).to_be_enabled()

    damaged = "Wrong passphrase, or the file is damaged or incomplete."
    attempt(good, PASSPHRASE + "x", damaged)
    attempt(good[:-1] + bytes([good[-1] ^ 1]), PASSPHRASE, damaged)
    attempt(good[:40] + good[40+4112:40+2*4112] + good[40:40+4112] + good[40+2*4112:], PASSPHRASE, damaged)
    attempt(good[:-4112], PASSPHRASE, "This file cannot be imported.")
    attempt(b"x" * 5000, PASSPHRASE, "This file cannot be imported.")
    expect(box.get_by_role("button", name="Review imported file")).to_have_count(0)
    attempt(good, PASSPHRASE, "File imported.")
    expect(box.get_by_role("button", name="Review imported file")).to_be_visible()
    attempt(good[:-1] + bytes([good[-1] ^ 1]), PASSPHRASE, damaged, replace=True)
    attempt(good, PASSPHRASE, "File imported.", replace=True)
    delete_copies(page, box)
    attempt(good, PASSPHRASE, "File imported.")
    assert box.evaluate("el => el.scrollWidth <= el.clientWidth")
    box.get_by_role("button", name="Close").click()
    # Until the restore is confirmed the live records keep the reversal.
    go(page, "Customers")
    card = page.locator("article")
    unfold(card).get_by_role("button", name="Billing history", exact=True).click()
    expect(card.locator(".billing")).to_contain_text("Reversal · #2")
    restore(page, origin, password, "imported file", "Payment · #1", "Recorded")
    restore(page, origin, password, "before last restore", "Reversal · #2", "Reversed")
    sign_out(page)
    print("PASS encrypted download, rejected files, separate import and reviewed restore")


def keep(page, origin, password):
    reverse(page, origin, password)
    transfer(page, origin, password)


def undo_deletion(page, origin, password, count=1):
    box = open_backups(page)
    box.get_by_role("button", name="Review backup 1").click()
    box.get_by_role("button", name="Restore this copy").click()
    expect(page.locator("#message")).to_have_text("Records restored. Sign in again.")
    sign_in(page, origin, password, count)


def several(page, origin, password):
    """Close two selected customers in one step, then restore both."""
    fold(page)
    page.get_by_role("button", name="Add customer").click()
    box = page.locator("dialog")
    box.get_by_label("Full name").fill("Second Lab")
    confirm(page)
    cards, tools = page.locator("article"), page.locator("#directory .receipt-tools")
    expect(cards).to_have_count(2)
    expect(page.locator(".choose:visible")).to_have_count(0)
    tools.get_by_role("button", name="Select customers").click()
    erase = tools.get_by_role("button", name="Delete selected")
    expect(erase).to_be_disabled()
    page.locator("#find").fill("Second Lab")
    tools.get_by_role("button", name="Select all shown").click()
    expect(tools).to_contain_text("1 customer selected")
    page.locator("#find").fill("")
    page.get_by_label("Select KH-001").check()
    expect(tools).to_contain_text("2 customers selected")
    page.locator("#find").fill("Second Lab")
    expect(tools).to_contain_text("2 customers selected, 1 hidden by the filter")
    assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
    erase.click()
    # Also the one that the filter hides is named before approval.
    expect(box).to_contain_text("KH-001 · " + NAME)
    expect(box).to_contain_text("· Second Lab ·")
    expect(box).to_contain_text("These accounts close for good.")
    assert box.evaluate("el => el.scrollWidth <= el.clientWidth")
    box.get_by_role("button", name="Delete 2 customers", exact=True).click()
    expect(page.locator("#message")).to_have_text("2 customers deleted. Backup 1 holds the earlier records. Open backups")
    expect(cards).to_have_count(0)
    undo_deletion(page, origin, password, 2)
    # Leave only the first customer for the later steps.
    manage(cards.filter(has_text="Second Lab"), "Delete customer")
    box.get_by_role("button", name="Delete customer", exact=True).click()
    expect(page.locator("#message")).to_contain_text("Customer deleted.")
    expect(cards).to_have_count(1)
    print("PASS several customers closed in one reviewed step")


def cleanup(page, origin, password):
    """Delete one receipt and one customer, each reviewed and then restored."""
    sign_in(page, origin, password, 1)
    go(page, "Billing")
    history = page.locator(".receipts")
    remove = history.get_by_role("button", name="Delete selected")
    expect(remove).to_be_hidden()
    page.locator("#billing").get_by_role("button", name="Select receipts").click()
    expect(remove).to_be_disabled()
    history.get_by_label("Select receipt KH-001 #1").check()
    expect(history).to_contain_text("1 receipt selected")
    remove.click()
    box = page.locator("dialog")
    expect(box).to_contain_text("It does not take money back")
    expect(box).to_contain_text("1 receipt from 1 customer")
    expect(box).to_contain_text("1 reversed or replaced receipt not counted in it")
    expect(box).to_contain_text("A new backup is saved first.")
    assert box.evaluate("el => el.scrollWidth <= el.clientWidth")
    # Going back changes nothing.
    box.get_by_role("button", name="Back").click()
    expect(box.get_by_role("button", name="Delete 1 receipt")).to_have_count(0)
    box.get_by_role("button", name="Close").click()
    expect(history.locator(".receipt")).to_have_count(1)
    remove.click()
    box.get_by_role("button", name="Delete 1 receipt").click()
    expect(page.locator("#message")).to_have_text("1 receipt deleted. Backup 1 holds the earlier records. Open backups")
    expect(history).to_contain_text("No matching receipts.")
    expect(remove).to_be_disabled()
    go(page, "Customers")
    card = page.locator("article")
    unfold(card).get_by_role("button", name="Billing history", exact=True).click()
    billing = card.locator(".billing")
    expect(billing).to_contain_text("Reversal · #2")
    billing.get_by_role("button", name="Older entry").click()
    expect(billing).to_contain_text("Receipt deleted · #1")
    expect(billing).to_contain_text("The payment details were deleted.")
    expect(billing).not_to_contain_text("৳1,000")
    go(page, "Billing")
    page.locator("#billing").get_by_role("button", name="Delete by date").click()
    box.get_by_role("button", name="Review", exact=True).click()
    expect(box).to_contain_text("Choose a date up to today.")
    box.get_by_label("Up to and including").fill(box.get_by_label("Up to and including").get_attribute("max"))
    box.get_by_label("Customer ID").fill("KH-001")
    box.get_by_role("button", name="Review", exact=True).click()
    expect(box).to_contain_text("There is nothing to delete.")
    box.get_by_role("button", name="Close").click()
    undo_deletion(page, origin, password)
    go(page, "Billing")
    expect(history).to_contain_text("bKash · TEST-1")
    print("PASS receipt deletion with impact, history entry and restore")
    go(page, "Customers")

    manage(card, "Delete customer")
    expect(box).to_contain_text("Removed: name, phone and 1 registered device.")
    expect(box).to_contain_text("Stays under the number KH-001: 1 receipt")
    # The reviewed state changed behind the open dialog.
    page.route("**/api/record-delete", lambda route: route.fulfill(status=400, content_type="application/json", body="{}"))
    box.get_by_role("button", name="Delete customer", exact=True).click()
    expect(box).to_contain_text("Nothing was deleted. The records or backups changed.")
    page.unroute("**/api/record-delete")
    box.get_by_role("button", name="Review", exact=True).click()
    box.get_by_role("button", name="Delete customer", exact=True).click()
    expect(page.locator("#message")).to_have_text("Customer deleted. Backup 1 holds the earlier records. Open backups")
    expect(card).to_have_count(0)
    page.locator("#message").get_by_role("button", name="Open backups").click()
    box.get_by_role("button", name="Review backup 1").click()
    expect(box).to_contain_text("Comes back: 1 customer who is not in your list now")
    expect(box).to_contain_text("CustomersAdded 1 · Removed 0 · Changed 0")
    box.get_by_role("button", name="Close").click()
    expect(page.locator("#message")).to_be_empty()
    go(page, "Billing")
    expect(history.locator(".receipt strong")).to_have_text("KH-001 · #1")
    undo_deletion(page, origin, password)
    expect(card.locator("h2")).to_have_text(NAME)
    manage(card, "Delete customer")
    # The answer is lost after the writer finished. Never claim a failure.
    page.evaluate("""() => { const send = window.fetch; window.fetch = async (...args) => {
        const reply = await send(...args);
        if (args[0] === '/api/record-delete') throw new TypeError('Lost answer');
        return reply; }; }""")
    box.get_by_role("button", name="Delete customer", exact=True).click()
    expect(page.locator("#message")).to_contain_text("Outcome uncertain.")
    sign_in(page, origin, password, 0)
    undo_deletion(page, origin, password)
    several(page, origin, password)
    assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
    database(page)
    sign_out(page)
    print("PASS customer deletion, stale review, lost answer and restore")


def health(page, panel):
    """Percentages and speeds from real readings, and no speed without two close ones."""
    tile = lambda label: panel.locator("#health .meters > div").filter(has_text=label)
    expect(tile("Memory")).to_contain_text(re.compile(r"(Normal|Busy|High)\d+%[\d.]+ [KMGT]?B of [\d.]+ [KMGT]?B · highest \d+%"))
    expect(tile("Internet (WAN)")).to_contain_text("Unavailable")
    expect(tile("Internet (WAN)").locator(".plot path:not(.area)[d^=M]")).to_have_count(0)
    page.wait_for_timeout(5500)
    panel.get_by_role("button", name="Refresh").click()
    expect(tile("Customer network")).to_contain_text(re.compile(r"Received [\d.]+ Mbps · sent [\d.]+ Mbps"))
    expect(tile("Customer network").locator(".plot path:not(.area)[d^=M]")).to_have_count(1)
    speeds = page.evaluate("""() => {
        const at = (received, sent, name = 'br0') => ({received, sent, name});
        return [healthSpeed(at('2000000', '1000000'), at('1000000', '1000000'), 1000),
            healthSpeed(at('1', '1'), at('9', '1'), 1000), healthSpeed(at('9', '9', 'br1'), at('1', '1'), 1000),
            healthSpeed(at('9', null), at('1', '1'), 1000), healthSpeed(at('9', '9'), at('1', '1'), 90001),
            healthSpeed(at('9', '9'), undefined, 0)];
    }""")
    assert speeds == [[8, 0], None, None, None, None, None], speeds
    # A missing reading or a long pause breaks the line.
    line = page.evaluate("""() => {
        const kept = healthPoints;
        healthPoints = [[0, 0], [30000, 50], [60000, null], [90000, 100], [300000, 100]].map(([at, memory]) => ({at, memory}));
        try { return healthLine('memory', 1800000, 100); } finally { healthPoints = kept; }
    }""")
    assert line == "M0.0 38.0h.1L3.3 20.0M10.0 2.0h.1M33.3 2.0h.1", line


def overview(page, origin, password):
    """Real link state and totals for the two lab links and a missing WAN."""
    sign_in(page, origin, password, 1)
    go(page, "Overview")
    panel = page.locator("#overview")
    panel.get_by_role("button", name="Refresh").click()
    expect(panel.locator("[role=status]")).to_have_text("Status updated.")
    row = lambda label: panel.locator("dl > div").filter(has_text=label).locator("dd")
    expect(row("Management")).to_have_text("Link up · management")
    expect(row("Customer network")).to_have_text("Link up · customer")
    expect(row("Internet (WAN)")).to_have_text("Not found on this router · absent0")
    totals = panel.locator("dl > div").filter(has_text="Received / sent").locator("dd")
    expect(totals.nth(0)).to_have_text(re.compile(r"^[\d.]+ [KM]?B / [\d.]+ [KM]?B$"))
    expect(totals.nth(2)).to_have_text("Unavailable")
    expect(panel.locator(".tile", has_text="Registered")).to_contain_text("1")
    expect(panel).to_contain_text("not customer usage")
    expect(row("Panel certificate")).to_have_text(re.compile(r"^Valid until \d+ \w+ \d{4}$"))
    warning = panel.locator(".overview-warning")
    expect(warning).to_be_hidden()
    for left, text in ((13.5, "ends in 13 days"), (1.5, "ends in 1 day,"), (.5, "ends today"), (-3, "has expired"), (29.5, "automatic renewal has not worked"), (30.5, None)):
        page.evaluate("left => renderCertificate({certificate: String(1.8e9 + left * 86400), clock: '1800000000'})", left)
        if text:
            expect(warning).to_contain_text(text)
            expect(warning).to_contain_text("Renew it in LuCI")
        else:
            expect(warning).to_be_hidden()
    health(page, panel)
    assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
    sign_out(page)
    assert page.evaluate("healthPoints.length") == 0
    print("PASS overview with real links, counters, health lines and account totals")


def usage(page, origin, password, up=1234567890, down=9876543210):
    """Saved readings appear with exact bytes and an honest incomplete day."""
    sign_in(page, origin, password, 1)
    note = page.locator("#traffic")
    expect(note).to_contain_text("Collecting data usage for 1 device.")
    expect(note).to_contain_text("Last saved")
    unfold(page.locator("article")).get_by_role("button", name="Data usage", exact=True).click()
    report = page.locator(".usage [aria-live]")
    whole = f"{up + down} bytes"
    # The records are of yesterday, which can be in another month.
    page.locator("#cards .usage").get_by_label("Period", exact=True).select_option("Daily")
    expect(report).to_contain_text("No recorded data")
    page.get_by_role("button", name="← Previous period").click()
    expect(report).to_contain_text(whole)
    expect(report).to_contain_text(f"↓ {down} · ↑ {up}")
    expect(report).to_contain_text("Device #1")
    expect(report).not_to_contain_text("Incomplete")
    report.get_by_role("button", name="View timeline for device #1").click()
    expect(report).to_contain_text("Current MAC · " + MAC)
    expect(report.locator("svg")).to_be_visible()
    assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
    page.get_by_role("button", name="← Previous period").click()
    expect(report).to_contain_text("Incomplete")
    page.get_by_role("button", name="← Previous period").click()
    expect(report).to_contain_text("No recorded data")
    expect(report).to_contain_text("No records")
    sign_out(page)
    print("PASS packaged reports: exact bytes, incomplete and missing days")


def hours(page, origin, password):
    """The daily chart shows measured two-hour parts where the router has them."""
    sign_in(page, origin, password, 1)
    go(page, "Usage")
    panel = page.locator("#totals")
    panel.locator("select").select_option("Daily")
    expect(panel.locator("figure.usage-chart")).not_to_contain_text("Two-hour parts")  # None today.
    panel.get_by_role("button", name="← Previous period").click()
    figure = panel.locator("figure.usage-chart")
    expect(figure).to_contain_text("Two-hour parts, Dhaka time.")
    expect(figure).to_contain_text("so 9.88 GB of this day is not in a part.")
    parts = figure.locator("svg > g")
    expect(parts).to_have_count(12)
    expect(parts.nth(0).locator("title")).to_have_text("12 AM – 2 AM · ↓ 2000 · ↑ 1000 bytes")
    expect(parts.nth(1).locator("title")).to_have_text("2 AM – 4 AM · ↓ 0 · ↑ 0 bytes")
    expect(parts.nth(2).locator("title")).to_have_text("4 AM – 6 AM · No recorded data")
    expect(parts.nth(11).locator("title")).to_have_text("10 PM – 12 AM · ↓ 13 · ↑ 1234000007 bytes")
    expect(parts.nth(11).locator("text")).to_have_text("10p")
    assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
    go(page, "Customers")
    card = page.locator("#cards > article").first
    unfold(card).get_by_role("button", name="Data usage").click()
    report = card.locator(".usage")
    report.get_by_label("Period", exact=True).select_option("Daily")
    report.get_by_role("button", name="← Previous period").click()
    expect(report.locator("svg > g").nth(11).locator("title")).to_have_text("10 PM – 12 AM · ↓ 5 · ↑ 1234000000 bytes")
    sign_out(page)
    print("PASS daily chart in measured two-hour parts")


def today(page, text, up, down):
    """The Overview shows today only. The records of yesterday stand in for it."""
    go(page, "Overview")
    panel, kinds = page.locator("#overview"), re.compile("/api/usage-(totals|chart)$")
    refresh = panel.get_by_role("button", name="Refresh")
    refresh.click()
    expect(panel).to_contain_text("Nothing counted yet")
    expect(panel).to_contain_text("No customer has used data today.")
    expect(panel.locator(".hero-links .first")).to_be_hidden()

    def yesterday(route):
        body = route.request.post_data
        if route.request.url.endswith("usage-chart"):
            parts = body.split(",")
            body = ",".join(parts[:4] + ["1"] + parts[5:])
        else:
            body = body[:2] + "0001" + body[6:]
        route.continue_(post_data=body)
    page.route(kinds, yesterday)
    refresh.click()
    expect(panel.locator(".hero-links .first")).to_have_text(text(up + down) + " today")
    expect(panel).to_contain_text(f"↓ Download {text(down)}↑ Upload {text(up)}")
    expect(panel.locator(".top-list button")).to_have_count(1)
    expect(panel.locator(".top-list button")).to_contain_text("KH-001")
    assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
    panel.locator(".top-list button").click()
    expect(page.locator("#find")).to_have_value("KH-001")
    go(page, "Overview")
    panel.locator(".hero-links .first").click()
    expect(page.locator("#totals select")).to_have_value("Daily")
    # A Refresh during a reading queues one more, so the stand-in stays until the end.
    page.unroute(kinds)


def totals(page, origin, password, up=1234567890, down=9876543210):
    """All customers together, their shares, and a way to the customer."""
    sign_in(page, origin, password, 1)
    go(page, "Usage")
    panel = page.locator("#totals")
    expect(panel.locator("select")).to_have_value("Monthly")
    expect(panel.locator("figure.usage-chart svg")).to_be_visible()
    panel.locator("select").select_option("Daily")
    expect(panel).to_contain_text("In progress")
    expect(panel.get_by_role("button", name="Next period →")).to_be_disabled()
    panel.get_by_role("button", name="← Previous period").click()
    text = lambda n: f"{(n + 5000000) // 10000000 / 100:.2f} GB"
    expect(panel.locator(".panel b")).to_have_text(text(up + down))
    expect(panel).to_contain_text(f"↓ Download {text(down)}↑ Upload {text(up)}")
    expect(panel).to_contain_text("Days with records: 1 of 1")
    row = panel.locator("article")
    expect(row).to_have_count(1)
    expect(row).to_contain_text("KH-001")
    expect(row).to_contain_text("100.0% of all")
    assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
    # A walk that a new reading ended is read once more.
    calls = []
    page.route("**/api/usage-chart", lambda route: (calls.append(1), route.fulfill(status=400, content_type="application/json", body="{}")
               if len(calls) == 1 else route.continue_()))
    panel.get_by_role("button", name="← Previous period").click()
    expect(panel).to_contain_text("Days with records: 1 of 1 · Incomplete")
    page.unroute("**/api/usage-chart")
    assert len(calls) > 1
    panel.get_by_role("button", name="← Previous period").click()
    expect(panel).to_contain_text("No recorded data")
    expect(panel.locator("article")).to_have_count(0)
    for _ in range(2):
        panel.get_by_role("button", name="Next period →").click()
        expect(row).to_have_count(1)
    row.get_by_role("button", name="Show customer").click()
    expect(page.locator("#find")).to_have_value("KH-001")
    expect(page.locator("#cards > article:visible")).to_have_count(1)
    expect(panel).to_be_hidden()
    today(page, text, up, down)
    sign_out(page)
    expect(panel.locator("article")).to_have_count(0)
    expect(page.locator("#overview .top-list button")).to_have_count(0)
    print("PASS usage of all customers: exact totals, shares and customer link")


# Every visible text with its colour and its place. Then the page without its letters, measured where they stood:
# a picture or a gradient counts as it is drawn.
SPOTS = """() => {
    const numbers = text => (text.match(/[\\d.]+/g) || []).map((n, i) => text.startsWith('color(srgb') && i < 3 ? n * 255 : +n), found = [];
    const dock = document.querySelector('#dock'), bar = dock?.checkVisibility() ? dock.getBoundingClientRect() : null;
    const walk = document.createTreeWalker(document.querySelector('dialog') || document.body, NodeFilter.SHOW_TEXT);
    for (let text; (text = walk.nextNode());) {
        const el = text.parentElement, style = getComputedStyle(el), range = document.createRange();
        if (!text.data.trim() || !el.checkVisibility() || style.clipPath === 'inset(50%)' || el.closest('button:disabled,option,.logo')) continue;
        range.selectNodeContents(text);
        for (const box of range.getClientRects()) {
            const top = document.elementFromPoint(box.left + box.width / 2, box.top + box.height / 2);
            // Not what scrolls out of sight or lies under something else, or in the shadow of the bar of a phone.
            if (box.width < 2 || !top || !(el.contains(top) || top.contains(el))) continue;
            if (bar && !dock.contains(el) && box.bottom > bar.top - 60 && box.top < bar.bottom + 60) continue;
            found.push({word:text.data.trim().slice(0, 30), color:numbers(el instanceof SVGElement ? style.fill : style.color),
                box:[box.left, box.top, box.width, box.height].map(Math.round)});
        }
    }
    return found;
}"""
BARE = """on => {
    const sheet = new CSSStyleSheet();
    sheet.replaceSync('*,*::before,*::after{color:transparent!important;transition:none!important;animation:none!important}svg text{fill:transparent!important}');
    document.adoptedStyleSheets = on ? [sheet] : [];
}"""
CONTRAST = """async ([png, spots]) => {
    const image = await createImageBitmap(new Blob([Uint8Array.from(atob(png), one => one.charCodeAt(0))], {type:'image/png'}));
    const paper = new OffscreenCanvas(image.width, image.height).getContext('2d', {willReadFrequently:true});
    paper.drawImage(image, 0, 0);
    const light = c => c.map(v => (v /= 255) <= .03928 ? v / 12.92 : ((v + .055) / 1.055) ** 2.4)
        .reduce((sum, v, i) => sum + v * [.2126, .7152, .0722][i], 0);
    const bad = [];
    let seen = 0;
    for (const {word, color, box:[x, y, w, h]} of spots) {
        if (x < 0 || y < 0 || x + w > image.width || y + h > image.height) continue;
        const data = paper.getImageData(x, y, w || 1, h || 1).data, sum = [0, 0, 0];
        data.forEach((v, i) => { if (i % 4 < 3) sum[i % 4] += v; });
        const back = sum.map(v => v / (data.length / 4)), part = color[3] ?? 1;
        const a = light(back.map((v, i) => color[i] * part + v * (1 - part))), b = light(back);
        const ratio = (Math.max(a, b) + .05) / (Math.min(a, b) + .05);
        seen++;
        if (ratio < 4.5) bad.push(ratio.toFixed(2) + ' ' + word);
    }
    return [seen, bad];
}"""


def contrast(page):
    """Texts that are hard to read: less than 4.5 to 1 against what is behind them."""
    size = page.viewport_size
    page.set_viewport_size({"width": size["width"], "height": page.evaluate("Math.max(innerHeight, document.documentElement.scrollHeight)")})
    page.evaluate("scrollTo(0, 0)")
    page.wait_for_timeout(400)  # Until pictures, letters and transitions are in place.
    spots = page.evaluate(SPOTS)
    page.evaluate(BARE, True)
    shot = base64.b64encode(page.screenshot()).decode()
    page.evaluate(BARE, False)
    page.set_viewport_size(size)
    seen, bad = page.evaluate(CONTRAST, [shot, spots])
    assert seen > 5, seen
    return bad


def theme(page, origin, password):
    """System, light and dark on every screen. The choice stays in the browser."""
    back = "getComputedStyle(document.body).backgroundColor"
    light, dark = "rgb(242, 246, 250)", "rgb(5, 13, 26)"
    page.emulate_media(color_scheme="light")
    page.goto(origin)
    choice = lambda name: page.get_by_role("group", name="Theme").get_by_role("button", name=name + " theme")
    expect(choice("System")).to_have_attribute("aria-pressed", "true")
    assert page.evaluate(back) == light
    page.emulate_media(color_scheme="dark")
    assert page.evaluate(back) == dark
    choice("Light").click()
    expect(choice("Light")).to_have_attribute("aria-pressed", "true")
    expect(choice("System")).to_have_attribute("aria-pressed", "false")
    assert page.evaluate(back) == light
    # The saved theme is in place before the main script has even arrived.
    page.route("**/app.js", lambda route: route.abort())
    page.reload()
    assert page.evaluate(back) == light
    # Without it no button pretends to work, and the page says why.
    expect(page.locator("#message")).to_contain_text("did not load completely")
    expect(page.get_by_role("button", name="Sign in")).to_be_disabled()
    page.unroute("**/app.js")
    page.evaluate("localStorage.setItem('kahaf.theme', 'other')")
    page.reload()
    expect(choice("System")).to_have_attribute("aria-pressed", "true")
    billing = page.get_by_text("Manage customers, payments").count()
    for name in ("light", "dark"):
        page.emulate_media(color_scheme="dark" if name == "light" else "light")
        choice(name.title()).click()
        assert page.evaluate("Object.entries({...localStorage}).join()") == "kahaf.theme," + name

        def check(place):
            assert page.evaluate(back) == (light if name == "light" else dark), place
            assert not (bad := contrast(page)), (name, place, bad)
            assert page.evaluate("document.documentElement.scrollWidth <= innerWidth"), place

        check("sign in")
        sign_in(page, origin, password, 1)
        check("customers")
        go(page, "Overview")
        check("overview")
        go(page, "Customers")
        if billing:
            go(page, "Billing")
            expect(page.locator(".receipt")).to_have_count(1)
            go(page, "Customers")
            unfold(page.locator("article")).get_by_role("button", name="Data usage", exact=True).click()
            report = page.locator(".usage [aria-live]")
            report.get_by_role("button", name="View timeline for device #1").click()
            expect(report.locator("svg")).to_be_visible()
            check("reports")
            unfold(page.locator("article")).get_by_role("button", name="Billing history", exact=True).click()
            expect(page.locator(".billing")).to_contain_text("Reversal")
            check("billing")
            box = open_backups(page)
            box.get_by_role("button", name="Review backup 1").click()
            expect(box).to_contain_text("Restoring replaces the live records")
            check("backups")
            box.get_by_role("button", name="Close").click()
            go(page, "Customers")
            manage(page.locator("article"), "Delete customer")
            expect(box).to_contain_text("Backup 1")
            check("deletion")
            box.get_by_role("button", name="Close").click()
        sign_out(page)
    print("PASS light, dark and system themes on every screen")


def usage_replaced(page, origin, password):
    usage(page, origin, password, 5, 7)


def usage_busy(page, origin, password):
    """A locked store delays a report. It never ends the session or billing."""
    sign_in(page, origin, password, 1)
    unfold(page.locator("article")).get_by_role("button", name="Data usage", exact=True).click()
    expect(page.locator(".usage [aria-live]")).to_contain_text("Report unavailable. Reopen to refresh.")
    unfold(page.locator("article")).get_by_role("button", name="Billing history", exact=True).click()
    expect(page.locator(".billing")).to_contain_text("Reversal")
    sign_out(page)
    print("PASS busy usage records leave billing available")


def usage_absent(page, origin, password):
    """No trusted store: say why, offer no report and invent nothing."""
    sign_in(page, origin, password, 1)
    note = page.locator("#traffic")
    expect(note).to_contain_text("Flow offloading is on")
    expect(note).to_contain_text("No usage records available yet.")
    unfold(page.locator("article"))
    expect(page.get_by_role("button", name="Data usage", exact=True)).to_have_count(0)
    fold(page)
    note.get_by_role("button").click()
    expect(note.get_by_role("button")).to_be_enabled()
    sign_out(page)
    print("PASS missing or unsafe usage records are not shown")


def access(page, origin, password):
    """The text follows the state file, and only a verified state is a claim."""
    fill, runtime = os.environ["KAHAF_FILL"], os.environ["KAHAF_RUNTIME"]
    scope = page.locator("#scope")

    def state(*values):
        subprocess.run([fill, runtime, "access", *map(str, values)], check=True, timeout=10)

    def again():
        scope.get_by_role("button").click()
        expect(scope.get_by_role("button")).to_be_enabled()
    state(1, 1, 1, 2)
    sign_in(page, origin, password, 1)
    expect(scope).to_contain_text("Internet access is enforced.")
    expect(scope).to_contain_text("Download and upload limits are enforced per customer")
    expect(scope).to_contain_text("1 device allowed. 2 registered devices blocked or expired.")
    expect(scope).to_contain_text("Unregistered devices have no internet")
    expect(scope.locator("summary")).to_have_text("What is enforced")
    expect(scope.locator("details p").first).to_be_hidden()
    expect(scope).to_contain_text("Priority is saved but not used")
    for share, text in ((1, "Customers share the line speed fairly, and priority is used."), (2, "Sharing the line speed failed."),
                        (3, "another program, such as SQM"), (4, "No internet connection was found")):
        state(1, 1, 1, 2, share)
        again()
        expect(scope).to_contain_text(text)
        expect(scope).to_contain_text("Internet access is enforced.")
    state(2, 1, 5, 0)
    again()
    expect(scope).to_contain_text("the router clock is not reliable yet. Plans are checked against 14/01/2027")
    for values, text in (((3, 1, 5, 0), "not reliably enforced. Flow offloading is on"),
                         ((4, 1, 5, 0), "The last rules stay in place."),
                         ((4, 0, 0, 0), "No rules are confirmed on the router."),
                         ((5, 0, 5, 0), "The router rules cannot be installed"),
                         ((6, 1, 5, 0), "Access enforcement stopped responding."),
                         ((1, 0, 5, 0), "Access enforcement status is not available.")):
        state(*values)
        again()
        expect(scope).to_contain_text(text)
        expect(scope).not_to_contain_text("Internet access is enforced")
        expect(scope).not_to_contain_text("5 devices allowed")
        expect(scope).to_contain_text("Speed limits are saved but not enforced.")
    assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
    os.unlink(os.path.join(runtime, "policy.state"))
    again()
    expect(scope).to_contain_text("Internet access is not enforced.")
    sign_out(page)
    print("PASS access status is enforced, waiting, offloaded, failed, silent or off as reported")


def undisturbed(page, origin, password):
    sign_in(page, origin, password, 1)
    for name, part in (("Overview", "#overview"), ("Devices", "#nearby")):
        with page.expect_response("**/api/foreign"):
            go(page, name)
            page.locator(part).get_by_role("button", name="Refresh").click()
        expect(page.locator(part + " .foreign-warning:visible")).to_have_count(0)
    sign_out(page)


def disturbance(page, origin, password, title, *texts):
    sign_in(page, origin, password, 1)
    for name, part in (("Overview", "#overview"), ("Devices", "#nearby")):
        go(page, name)
        page.locator(part).get_by_role("button", name="Refresh").click()
        note = page.locator(part + " .foreign-warning:visible")
        expect(note.locator("strong")).to_have_text(title)
        for text in texts:
            expect(note).to_contain_text(text)
        assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
    if os.environ.get("KAHAF_SHOTS"):
        page.screenshot(path=os.environ["KAHAF_SHOTS"] + "-" + title.split()[0].lower() + ".png")
    sign_out(page)
    expect(page.locator(".foreign-warning:visible")).to_have_count(0)


def disturbed(page, origin, password):
    disturbance(page, origin, password, "Another router on the network",
                "Router 192.168.0.50 gives out addresses of its own · cable lan2 · MAC 02:00:00:00:00:50 · now",
                "A device announces itself as an IPv6 router · Wi-Fi phy0-ap1 · MAC 02:00:00:00:00:51 · 2 hours ago",
                "A device uses this router's address 10.66.0.1 · cable lan3 · MAC 02:00:00:00:00:52 · 10 minutes ago",
                "This router blocks it.", "stop by themselves", "turn off the DHCP server of that router")


def disturbance_watched(page, origin, password):
    disturbance(page, origin, password, "Another router on the network", "It is not blocked")


def disturbance_failed(page, origin, password):
    disturbance(page, origin, password, "Protection against other routers is not working", "The rules could not be installed.")
    print("PASS another router on the customer network, on Overview and Devices")


def pick(section, *wanted):
    """The three rows of filters on the Devices page. A row that is not named shows all."""
    rows = {"Online or offline": "All", "With or without a customer": "All", "Connection": "Any link"}
    kinds = {"Online": "Online or offline", "Offline": "Online or offline", "Assigned": "With or without a customer",
             "Unassigned": "With or without a customer", "Wi-Fi": "Connection", "Cable": "Connection"}
    rows.update({kinds[one]: one for one in wanted})
    for name, text in rows.items():
        row = section.get_by_role("group", name=name)
        if not row.is_visible():
            continue
        button = row.get_by_role("button", name=re.compile("^" + text + r"\b"))  # A count can follow.
        button.click()
        expect(button).to_have_attribute("aria-pressed", "true")
        expect(row.locator("[aria-pressed=true]")).to_have_count(1)


def away(page, origin, password):
    sign_in(page, origin, password, 1)
    go(page, "Devices")
    section = page.locator("#nearby")
    expect(section.get_by_role("status")).to_have_text("5 devices, 5 not registered. 1 registered but not here now.")
    pick(section, "Offline", "Assigned")
    card = section.locator("article")
    expect(card).to_have_count(1)
    expect(card.locator("h2")).to_have_text(NAME)
    expect(card).to_contain_text("02:AB:00:00:00:21")
    expect(card).to_contain_text("Last seen just now")
    expect(card.get_by_role("button", name="Show customer KH-001")).to_be_visible()
    sign_out(page)
    print("PASS registered device that left, with its last seen time")


def nearby(page, origin, password):
    """Find, filter and register a device that the router sees."""
    sign_in(page, origin, password, 1)
    go(page, "Overview")
    tiles, section = page.locator("#overview .tile"), page.locator("#nearby")
    expect(tiles.filter(has_text="Unassigned").locator("b")).to_have_text("5")
    tiles.filter(has_text="Online devices").click()
    expect(section.get_by_role("status")).to_have_text("6 devices, 5 not registered.")
    expect(section.locator("article")).to_have_count(3)
    go(page, "Overview")
    expect(tiles.filter(has_text="Online devices").locator("b")).to_have_text("3")
    tiles.filter(has_text="Unassigned").click()
    expect(section.locator("article")).to_have_count(5)
    pick(section)
    go(page, "Devices")
    status = section.get_by_role("status")
    expect(status).to_have_text("6 devices, 5 not registered.")
    expect(page.locator("#directory")).to_be_hidden()
    expect(section.locator("article")).to_have_count(6)
    phone = section.locator("article").filter(has_text="Rahim-Phone")
    expect(phone).to_contain_text("00:11:22:33:44:52")
    expect(phone).to_contain_text("Online · 10.23.2.52")
    expect(phone).to_contain_text("Wi-Fi · phy0-ap0")
    expect(phone.locator(".chip")).to_have_text("Unassigned")
    link = phone.get_by_role("link", name="Open router page of Rahim-Phone")
    assert [link.get_attribute(one) for one in ("href", "target", "rel")] == ["http://10.23.2.52/", "_blank", "noopener noreferrer"]
    expect(section.locator("article").filter(has_text="Address reserved").get_by_role("link")).to_have_count(0)
    expect(section).to_contain_text("Address reserved, not seen now · 10.23.2.55")
    assert not section.locator("img").count()
    assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
    for one, count in (("Wi-Fi", 2), ("Cable", 2), ("Assigned", 1)):
        pick(section, one)
        expect(section.locator("article")).to_have_count(count)
    # A registered device carries the name that the owner gave to its customer.
    own = section.locator("article")
    expect(own.locator("h2")).to_have_text(NAME)
    expect(own.get_by_role("link")).to_have_attribute("aria-label", f"Open router page of {NAME}, 02:AB:00:00:00:21")
    own.get_by_role("button", name=f"Check connection of {NAME}, 02:AB:00:00:00:21").click()
    expect(page.locator("#check > p").first).to_have_text(NAME)
    page.locator("#check").get_by_role("button", name="Close").click()
    pick(section)
    look, cards = section.get_by_label("Search devices"), section.locator("article")
    for text, count in (("rahim", 1), ("00-11-22-33-44-5", 4), ("001122334452", 1), ("10.23.2.52", 1), ("KH-1", 1), ("১০.২৩.২.৫২", 1),
                        (NAME, 1), ("nothing", 0)):
        look.fill(text)
        expect(section.locator("article")).to_have_count(count)
    expect(section).to_contain_text("No matching devices.")
    look.fill("rahim")
    pick(section, "Assigned")
    expect(section.locator("article")).to_have_count(0)
    pick(section, "Unassigned")
    expect(section.locator("article")).to_have_count(1)
    # Approve only fills in the usual form. Nothing is saved without its own confirmation.
    section.get_by_role("button", name="Approve Rahim-Phone").click()
    picker = page.get_by_role("dialog", name="Approve device")
    expect(picker).to_contain_text("Rahim-Phone · 00:11:22:33:44:52")
    expect(picker.locator(".picker-list button")).to_have_count(1)
    assert picker.evaluate("el => el.scrollWidth <= el.clientWidth")
    picker.get_by_label("Customer").fill("nobody")
    expect(picker.get_by_role("status")).to_have_text("No matching customers.")
    picker.get_by_label("Customer").fill("kh-1")
    picker.get_by_role("button", name="KH-001").click()
    dialog = page.locator("dialog")
    typed = dialog.get_by_label("New MAC address")
    expect(typed).to_have_value("00:11:22:33:44:52")
    expect(dialog.get_by_label("Unregistered devices on the network")).to_have_value("00:11:22:33:44:52")
    # Colons come by themselves, and the cursor stays where the owner types.
    typed.fill("")
    typed.press_sequentially("02ab0000003")
    expect(typed).to_have_value("02:AB:00:00:00:3")
    typed.press("Backspace")
    typed.press("Backspace")
    expect(typed).to_have_value("02:AB:00:00:0")
    typed.evaluate("el => el.setSelectionRange(2, 2)")
    typed.press_sequentially("c")
    expect(typed).to_have_value("02:CA:B0:00:00")
    assert typed.evaluate("el => el.selectionStart") == 4
    for given, wanted in (("02-ab-00-00-00-31", "02:AB:00:00:00:31"), ("02ab.0000.0031", "02:AB:00:00:00:31"), ("no address", "no address")):
        typed.fill(given)
        expect(typed).to_have_value(wanted)
    dialog.get_by_role("button", name="Review details").click()
    expect(dialog.get_by_role("status")).to_have_text("Check the MAC address.")
    dialog.get_by_role("button", name="Close").click()
    look.fill("")
    pick(section, "Assigned")
    section.get_by_role("button", name="Show customer KH-001").click()
    expect(page.locator("#find")).to_have_value("KH-001")
    card = page.locator("article:visible")
    expect(card).to_have_count(1)
    manage(card, "Add device")
    dialog = page.locator("dialog")
    dialog.get_by_label("Unregistered devices on the network").select_option("00:11:22:33:44:52")
    expect(dialog.get_by_label("New MAC address")).to_have_value("00:11:22:33:44:52")
    dialog.get_by_role("button", name="Review details").click()
    expect(dialog.get_by_role("button", name="Confirm", exact=True)).to_be_visible()
    dialog.get_by_role("button", name="Close").click()
    # The speed limits of a new customer follow when asked for. No customer is made here.
    for route in ("review", "confirm"):
        page.route("**/api/customer-" + route, lambda route: route.fulfill(content_type="application/json", body='{"owner":"1"}'))
    # Closing the customer leads back to the list it was opened from, with its filter.
    fold(page)
    expect(section).to_be_visible()
    expect(cards).to_have_count(1)
    go(page, "Customers")
    page.get_by_role("button", name="Add customer").click()
    dialog.get_by_label("Full name").fill("New")
    dialog.get_by_label("Set speed limits and priority next").check()
    dialog.get_by_role("button", name="Review details").click()
    dialog.get_by_role("button", name="Confirm", exact=True).click()
    expect(dialog.get_by_role("heading")).to_have_text("Speed limits · KH-001")
    dialog.get_by_role("button", name="Close").click()
    page.unroute("**/api/customer-review")
    page.unroute("**/api/customer-confirm")
    # A long list opens in parts, and a search starts it again.
    macs = [f"0a00000000{i:02x}" for i in range(130)]

    def many(route):
        rows = [m for m in macs if m > route.request.post_data][:48]
        frame = "00" + f"{len(rows):02x}" + "".join(m + f"{1:016x}" + "ffffffff" + "00000000" for m in rows)
        route.fulfill(content_type="application/json", body='{"frame":"%s"}' % frame.ljust(2116, "0"))
    page.route("**/api/seen", many)
    go(page, "Devices")
    pick(section)
    expect(status).to_have_text("6 devices, 5 not registered. 130 registered but not here now.")
    cards, further = section.locator("article"), section.get_by_role("button", name="Show more devices")
    for count in (30, 60, 90, 120, 136):
        expect(cards).to_have_count(count)
        further.click() if count < 136 else expect(further).to_be_hidden()
    look.fill("0a:00")
    expect(cards).to_have_count(30)
    page.unroute("**/api/seen")
    sign_out(page)
    expect(section.locator("article")).to_have_count(0)
    expect(further).to_be_hidden()
    print("PASS nearby devices: filter, search, approval, colons, customer link and address picker")


def no_guests(page, origin, password):
    sign_in(page, origin, password, 1)
    go(page, "Devices")
    section = page.locator("#nearby")
    section.get_by_role("button", name="Guest", exact=True).click()
    expect(section.get_by_role("status")).to_have_text("The guest Wi-Fi is not set up or is off. It is on the Network page.")
    expect(section.locator("article")).to_have_count(0)
    sign_out(page)


def others(page, origin, password):
    """The own network and the guest Wi-Fi on the Devices page: look only, no plan and no approval."""
    sign_in(page, origin, password, 1)
    go(page, "Devices")
    section = page.locator("#nearby")
    status, cards, choice = section.get_by_role("status"), section.locator("article"), section.get_by_role("group", name="With or without a customer")
    tab = lambda name: section.get_by_role("button", name=name, exact=True)
    expect(tab("Customers")).to_have_attribute("aria-pressed", "true")
    pick(section, "Unassigned")
    tab("Home").click()
    expect(status).to_contain_text("online now.")
    expect(choice).to_be_hidden()
    laptop = cards.filter(has_text="Home-Laptop")
    expect(laptop).to_contain_text("Online · 10.23.1.60")
    expect(laptop).to_contain_text("00:11:22:33:44:60")
    expect(laptop.get_by_role("link", name="Open router page of Home-Laptop")).to_have_attribute("href", "http://10.23.1.60/")
    expect(cards.filter(has_text="02:AB:00:00:00:21")).to_contain_text("Registered for " + NAME)
    expect(section).not_to_contain_text("Rahim-Phone")
    for name in ("Approve", "Check connection"):
        expect(section.get_by_role("button", name=name)).to_have_count(0)
    section.get_by_label("Search devices").fill("laptop")
    expect(cards).to_have_count(1)
    section.get_by_label("Search devices").fill("")
    for width in (320, 390, 1280):
        page.set_viewport_size({"width": width, "height": 800})
        assert page.evaluate("document.documentElement.scrollWidth <= innerWidth"), width
        if os.environ.get("KAHAF_SHOTS"):
            page.screenshot(path=f"{os.environ['KAHAF_SHOTS']}-home-{width}.png", full_page=True)
    tab("Guest").click()
    expect(status).to_have_text("2 devices, 1 online now.")
    expect(cards.filter(has_text="Visitor")).to_contain_text("Wi-Fi · phy0-ap2")
    expect(cards.filter(has_text="00:11:22:33:44:71")).to_contain_text("Not seen for some minutes · 10.77.0.21")
    expect(section.get_by_role("link")).to_have_count(0)
    pick(section, "Online")
    expect(cards).to_have_count(1)
    # A slow answer for one network never lands under another one.
    held = []
    page.route("**/api/nearby-other", lambda route: held.append(route))
    tab("Home").click()
    expect(status).to_have_text("Checking…")
    tab("Customers").click()
    page.wait_for_function("() => nearbyNet === 0")
    held[0].continue_()
    page.unroute("**/api/nearby-other")
    expect(status).to_contain_text("not registered.")
    pick(section)
    expect(section).to_contain_text("Rahim-Phone")
    expect(section).not_to_contain_text("Home-Laptop")
    # A broken answer is said, and the counts of the Overview lead back to the customers.
    page.route("**/api/nearby-other", lambda route: route.fulfill(content_type="application/json", body='{"frame":"00ff"}'))
    tab("Home").click()
    expect(status).to_have_text("Could not read the devices.")
    page.unroute("**/api/nearby-other")
    go(page, "Overview")
    page.locator("#overview .tile").filter(has_text="Online devices").click()
    expect(tab("Customers")).to_have_attribute("aria-pressed", "true")
    # The kernel may call the phone stale by now, so look at all devices.
    pick(section)
    expect(section).to_contain_text("Rahim-Phone")
    sign_out(page)
    expect(cards).to_have_count(0)
    print("PASS devices of the own network and of guests in the panel, at 320, 390 and 1280 px")


def names(page, origin, password):
    """Many customers with a device. Their names stand on the Devices page, also when an answer is broken."""
    page.goto(origin)
    page.locator("#password").fill(password)
    page.get_by_role("button", name="Sign in").click()
    go(page, "Devices")
    section, long = page.locator("#nearby"), "ক" * 42
    status, look, titles = section.get_by_role("status"), section.get_by_label("Search devices"), section.locator("article h2")
    expect(status).to_contain_text("registered but not here now.")
    for text, wanted in (("load 128", ["Load 1280", "Load 1280", "Load 1281"]), ("kh-1281", ["Load 1281"]), (long + "০৭", [long + "07"]),
                         ("রহিম", [NAME])):
        look.fill(text)
        expect(titles).to_have_text(wanted)
    look.fill("ক")
    expect(titles).to_have_count(30)
    assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
    # The name of the device itself moves below, and stays a text.
    look.fill("kh-001")
    expect(titles).to_have_count(1)
    page.evaluate("nearbyRows.find(row => row.owner === '1').name = '<b>phone'; renderNearby()")
    expect(titles).to_have_text(NAME)
    expect(section.locator("article")).to_contain_text("Device name · <b>phone")
    page.evaluate("nearbyNames.set('1', '<img src=x>'); renderNearby()")
    expect(titles).to_have_text("<img src=x>")
    # Without the names the list stays, with the names from before.
    refresh = section.get_by_role("button", name="Refresh")
    for body in ("00ff", "00" + f"{1:016x}01ff".ljust(3218, "0"), "01".ljust(3220, "0")):
        page.route("**/api/names", lambda route: route.fulfill(content_type="application/json", body='{"frame":"%s"}' % body))
        page.evaluate("nearbyNames.set('1', 'Before')")
        with page.expect_response("**/api/names"):
            refresh.click()
        expect(status).to_contain_text("registered but not here now.")
        expect(titles).to_have_text("Before")
        page.unroute("**/api/names")
    # Or with the customer numbers, if there are none yet.
    page.route("**/api/names", lambda route: route.fulfill(status=400, content_type="application/json", body="{}"))
    page.evaluate("nearbyNames.clear()")
    refresh.click()
    expect(titles).to_have_text("KH-001")
    page.unroute("**/api/names")
    refresh.click()
    expect(titles).to_have_text(NAME)
    sign_out(page)
    assert page.evaluate("nearbyNames.size") == 0
    print("PASS customer names on the Devices page: search, long names, plain text, broken answers")


def find(page, origin, password):
    """More customers than the first page. The router searches, the page reads only the matches."""
    page.goto(origin)
    page.locator("#password").fill(password)
    page.get_by_role("button", name="Sign in").click()
    go(page, "Customers")
    cards, seen, term = page.locator("#cards > article"), page.locator("#cards > article:visible"), page.locator("#find")
    state, found, more = page.locator("#accountState"), page.locator("#matches"), page.locator("#more")
    expect(cards).to_have_count(9)
    expect(more).to_be_enabled()
    reads = []
    page.on("request", lambda one: reads.append(one.url.rsplit("/", 1)[1]))
    # The pages read their own numbers first, without the timers of the live speeds.
    page.wait_for_timeout(700)
    while reads:
        reads.clear()
        page.wait_for_timeout(700)
    # Typing is enough. One search and one card.
    term.fill("load 1234")
    expect(found).to_have_text("1 customer found")
    expect(seen.locator("h2")).to_have_text(["Load 1234"])
    assert reads == ["find", "customer-rows"], reads
    term.fill("02:CD:00:AB")
    expect(seen.locator("h2")).to_have_text(["Load 1280"])
    expect(found).to_have_text("1 customer found")
    term.fill("মায়া")
    expect(seen).to_have_count(2)
    term.fill("nobody has this name")
    expect(found).to_have_text("No matching customers.")
    # A filter goes on in parts of 25, each one asked for. One more is here already.
    term.fill("")
    state.select_option("Expired")
    expect(found).to_have_text("26 of 38 loaded · More to check", timeout=20000)
    page.get_by_role("button", name="Search remaining records").click()
    expect(found).to_have_text("28 customers found")
    expect(page.locator("#scan")).to_be_hidden()
    # The full list goes on behind the last card, without a customer twice.
    page.get_by_role("button", name="Clear filters").click()
    before = cards.count()
    more.click()
    expect(cards).to_have_count(before + 9)
    expect(more).to_be_enabled()
    ids = [int(text.split("#")[1].split(" ")[0]) for text in cards.locator("> small").all_text_contents()]
    assert ids == sorted(set(ids)), ids
    assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
    # An answer that is not a search result changes nothing.
    page.route("**/api/find", lambda route: route.fulfill(status=200, content_type="application/json", body='{"frame":"00ff"}'))
    term.fill("load 1150")
    expect(page.locator("#message")).to_have_text("Invalid search result")
    expect(found).to_contain_text("More to check")
    page.unroute("**/api/find")
    page.locator("#scan").click()
    expect(found).to_have_text("1 customer found")
    sign_out(page)
    print("PASS search beyond the first page: typed text, MAC part, state in parts, order kept")


def check(page, origin, password):
    """What the router knows about one device, and what stands in its way."""
    sign_in(page, origin, password, 1)
    go(page, "Devices")
    page.locator("#nearby").get_by_role("button", name="Check connection of Rahim-Phone").click()
    box = page.locator("#check")
    result, lines = box.get_by_role("status"), box.locator(".check-steps > div")
    expect(result).to_have_text("No clear fault. One point is not certain.")
    expect(lines).to_have_count(4)
    expect(lines.nth(0)).to_contain_text("A server outside answered the router in ")
    expect(lines.nth(1)).to_contain_text("On Wi-Fi, phy0-ap0.")
    expect(lines.nth(2)).to_contain_text("10.23.2.52")
    expect(lines.nth(3)).to_contain_text("Not registered to a customer. Access is not enforced now")
    assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
    box.get_by_role("button", name="Check again").click()
    expect(result).to_have_text("No clear fault. One point is not certain.")
    box.get_by_role("button", name="Close").click()
    expect(box).to_have_count(0)
    # Every other verdict, from the same function.
    row = {"mac": "AA", "state": 1, "address": "10.0.0.2", "owner": "1", "name": "", "via": 1, "port": "lan1"}
    fine = {"probe": {"route": True, "dns": 1, "took": 9}, "rows": [row], "row": row, "account": {"state": "Active"}, "access": 1}
    for change, text, verdict in (
            ({}, "KH-001 · Active", "Nothing on the router"),
            ({"account": {"state": "Expired"}}, "KH-001 is expired.", "first: account"),
            ({"account": {"state": "Blocked"}, "access": 0}, "is blocked. Access is not enforced now", "not certain"),
            ({"account": {"state": "Blocked"}, "access": None}, "not certain", "not certain"),
            ({"account": None}, "could not be read", "not certain"),
            ({"row": {**row, "owner": "0"}}, "Not registered", "first: account"),
            ({"row": {**row, "state": 3}}, "does not see this device", "first: connection"),
            ({"row": None}, "does not see this device", "first: connection"),
            ({"row": {**row, "address": ""}}, "has no address", "first: address"),
            ({"rows": [row, {**row, "mac": "BB"}]}, "also used by BB", "first: address"),
            ({"probe": None}, "Could not be checked", "not certain"),
            ({"probe": {"route": False, "dns": 0, "took": 0}}, "no internet route", "first: internet"),
            ({"probe": {"route": True, "dns": 0, "took": 0}}, "provider may be down", "first: internet"),
            ({"probe": {"route": True, "dns": 2, "took": 0}}, "usable answer", "first: internet"),
            ({"probe": {"route": True, "dns": 3, "took": 0}}, "not running", "first: internet")):
        one = {**fine, **change}
        steps, said = page.evaluate("""x => { if (x.row && x.rows[0].mac === x.row.mac) x.rows[0] = x.row;
            const s = checkSteps(x); return [s.map(one => one.text).join(" "), checkResult(s)]; }""", one)
        assert text in steps and verdict in said, (change, steps, said)
    sign_out(page)
    print("PASS connection check of one device: evidence, order of faults and no claim without enforcement")


def open_system(page):
    go(page, "System")
    section = page.locator("#system")
    expect(page.locator("#directory")).to_be_hidden()
    return section


def switch(page, section, label):
    section.get_by_role("button", name=label).click()
    box = page.locator("#switchReview")
    box.get_by_role("button", name=label.split(" ", 2)[0] + " " + label.split(" ", 2)[1] + " now").click()
    expect(box).to_have_count(0)
    expect(page.locator("#systemStatus")).to_contain_text("Saved.")


def services(page, origin, password):
    """In the guest: real configuration and supervisor behind the page."""
    sign_in(page, origin, password, 1)
    section = open_system(page)
    expect(section.get_by_role("button", name="Turn on customer notice page")).to_be_disabled()
    switch(page, section, "Turn on data usage collection")
    expect(section.get_by_role("button", name="Turn off data usage collection")).to_be_enabled()
    keep_history(page)
    plan_restart(page)
    sign_out(page)
    print("PASS a service turned on from the browser")


def system(page, origin, password):
    """Every change is explained first, and enforcement names the devices at risk."""
    sign_in(page, origin, password, 1)
    section = open_system(page)
    expect(section.locator("article")).to_have_count(3)
    expect(section.get_by_text("Setting: off")).to_have_count(3)
    expect(section.get_by_role("button", name="Turn on customer notice page")).to_be_disabled()
    expect(section).to_contain_text("configuration is not complete")
    label = "Turn on access and speed limit enforcement"
    section.get_by_role("button", name=label).click()
    box = page.locator("#switchReview")
    expect(box.get_by_role("status")).to_contain_text(
        "5 devices on the network now are not registered and will lose internet at once.")
    assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
    box.get_by_role("button", name="Cancel").click()
    expect(box).to_have_count(0)
    expect(section.get_by_text("Setting: off")).to_have_count(3)
    switch(page, section, label)
    expect(section.get_by_text("Setting: on")).to_have_count(1)
    go(page, "Overview")
    expect(section).to_be_hidden()
    open_system(page)
    expect(section.get_by_role("button", name="Turn off access and speed limit enforcement")).to_be_enabled()
    sign_out(page)
    expect(section.locator("article")).to_have_count(0)
    print("PASS system page: review, cancel, devices at risk and saved state")


def wifi(page, origin, password):
    """An owner keeps a change, lets one expire and sees what cannot be used."""
    sign_in(page, origin, password, 1)
    go(page, "Network")
    section, state = page.locator("#wifi"), page.locator("#wifiStatus")
    cards, pending = section.locator(".nearby-list").first.locator("article"), section.locator(".wifi-pending")
    expect(cards).to_have_count(2)
    expect(cards.nth(0)).to_contain_text("Rahim's shop")
    expect(cards.nth(0)).to_contain_text("2.4 GHz")
    expect(section.locator(".nearby-list").first).not_to_contain_text("Owner")
    expect(page.locator("#home article")).to_have_count(1)
    expect(page.locator("#home article")).to_contain_text("Owner")
    expect(pending).to_be_hidden()

    def edit(index):
        cards.nth(index).get_by_role("button").click()
        return page.locator("#wifiEditor")
    box = edit(1)
    expect(box.get_by_label("Password", exact=True)).to_be_hidden()
    box.get_by_label("Security").select_option("2")
    box.get_by_role("button", name="Apply").click()
    expect(box.get_by_role("status")).to_contain_text("needs a password")
    box.get_by_role("button", name="Cancel").click()
    box = edit(0)
    box.get_by_role("button", name="Apply").click()
    expect(box.get_by_role("status")).to_contain_text("without an apostrophe")
    box.get_by_label("Wi-Fi name").fill("Shop Wi-Fi")
    assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
    box.get_by_role("button", name="Apply").click()
    expect(pending).to_be_visible()
    expect(pending).to_contain_text("seconds left")
    expect(cards.nth(0)).to_contain_text("Shop Wi-Fi")
    expect(cards.nth(0).get_by_role("button")).to_be_disabled()
    pending.get_by_role("button", name="Keep new settings").click()
    expect(state).to_have_text("The new settings are kept.")
    expect(pending).to_be_hidden()
    box = edit(0)
    box.get_by_label("Wi-Fi name").fill("Mistake")
    box.get_by_role("button", name="Apply").click()
    expect(cards.nth(0)).to_contain_text("Mistake")
    expect(cards.nth(0)).to_contain_text("Shop Wi-Fi", timeout=40000)
    expect(pending).to_be_hidden()
    sign_out(page)
    expect(cards).to_have_count(0)
    print("PASS network page: confirm, automatic return, missing password and unsafe name")


def wifi_apart(page, origin, password):
    """The rest of a network stays as it is when only this box is ticked."""
    sign_in(page, origin, password, 1)
    go(page, "Network")
    card, pending = page.locator("#wifiList article").first, page.locator(".wifi-pending")
    expect(card).to_contain_text("can reach each other")
    card.get_by_role("button").click()
    box = page.locator("#wifiEditor")
    box.get_by_label("Wi-Fi name").fill("Shop Wi-Fi")
    expect(box.get_by_label("Keep devices on this Wi-Fi apart")).not_to_be_checked()
    box.get_by_label("Keep devices on this Wi-Fi apart").check()
    box.get_by_role("button", name="Apply").click()
    expect(card).to_contain_text("are kept apart")
    pending.get_by_role("button", name="Keep new settings").click()
    expect(pending).to_be_hidden()
    sign_out(page)
    print("PASS customer devices on one Wi-Fi kept apart")


def radio(page, origin, password):
    sign_in(page, origin, password, 1)
    go(page, "Network")
    cards, pending = page.locator("#radio article"), page.locator(".wifi-pending")
    expect(cards).to_have_count(2)
    expect(cards.nth(0)).to_contain_text("Channel: Automatic")
    expect(cards.nth(1)).to_contain_text("Channel: 100")
    expect(cards.nth(1)).to_contain_text("Wi-Fi 6 (ax), 160 MHz")
    expect(cards.nth(1)).to_contain_text("Country: BD · switched off")
    edit = cards.nth(1).get_by_role("button", name="Edit 5 GHz radio")
    # While the settings are read again, a press would do nothing, so it is not offered.
    page.evaluate("""() => {
        const ask = askRadio;
        askRadio = async frame => { await new Promise(go => { window.goOn = go; }); askRadio = ask; return ask(frame); };
        loadRadios();
    }""")
    expect(edit).to_be_disabled()
    page.evaluate("goOn()")
    edit.click()
    box = page.locator("#radioEditor")
    expect(box).to_contain_text("country of the router (BD)")
    expect(box).to_contain_text("Your other Wi-Fi networks on this radio change too.")
    for label, kept in (("Channel", "Keep: 100"), ("Mode", "Keep: Wi-Fi 6 (ax), 160 MHz"), ("Power", "Keep: 23 dBm")):
        expect(box.get_by_label(label).locator("option:checked")).to_have_text(kept)
    assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
    # Bangladesh has only the upper channels, so nothing else is offered.
    expect(box.get_by_label("Country")).to_be_hidden()
    assert box.get_by_label("Channel").locator("option").all_inner_texts() == ["Keep: 100", "Automatic", "149", "153", "157", "161"]
    box.get_by_label("Channel").select_option(label="153")
    box.get_by_label("Mode").select_option(label="Wi-Fi 6 (ax), 80 MHz")
    box.get_by_role("button", name="Apply").click()
    expect(pending).to_contain_text("seconds left")
    expect(cards.nth(1)).to_contain_text("Channel: 153")
    expect(cards.nth(1)).to_contain_text("80 MHz")
    expect(cards.nth(1)).to_contain_text("Power: 23 dBm")
    expect(edit).to_be_disabled()
    expect(cards.nth(1).get_by_role("button", name="Use a channel for Bangladesh")).to_have_count(0)
    pending.get_by_role("button", name="Go back now").click()
    expect(page.locator("#wifiStatus")).to_have_text("The earlier settings are back.")
    expect(cards.nth(1)).to_contain_text("Channel: 100")
    sign_out(page)
    expect(cards).to_have_count(0)
    print("PASS radio settings: present values kept, changed and taken back")


def radio_local(page, origin, password):
    """5 GHz on channel 36 without a country, as OpenWrt starts: one button for the phones that do not show it."""
    sign_in(page, origin, password, 1)
    go(page, "Network")
    cards, pending, box = page.locator("#radio article"), page.locator(".wifi-pending"), page.locator("#radioEditor")
    expect(cards.nth(0).get_by_role("button")).to_have_count(1)
    expect(cards.nth(1)).to_contain_text("Some phones in Bangladesh do not show 5 GHz on this setting.")
    cards.nth(1).get_by_role("button", name="Edit 5 GHz radio").click()
    channel, country, chosen = box.get_by_label("Channel"), box.get_by_label("Country"), "option:checked"
    assert channel.locator("option").all_inner_texts() == ["Automatic", "36", "40", "44", "48"]
    expect(country.locator(chosen)).to_have_text("Keep: not set")
    country.select_option(label="Bangladesh (BD)")
    assert channel.locator("option").all_inner_texts() == ["Automatic", "149", "153", "157", "161"]
    expect(channel).to_have_value("149")
    country.select_option(label="Keep: not set")
    expect(channel).to_have_value("36")
    box.get_by_role("button", name="Cancel").click()
    cards.nth(1).get_by_role("button", name="Use a channel for Bangladesh").click()
    for field, text in ((country, "Bangladesh (BD)"), (channel, "149"), (box.get_by_label("Mode"), "Wi-Fi 6 (ax), 80 MHz")):
        expect(field.locator(chosen)).to_have_text(text)
    assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
    box.get_by_role("button", name="Apply").click()
    expect(pending).to_contain_text("seconds left")
    pending.get_by_role("button", name="Keep new settings").click()
    expect(pending).to_be_hidden()
    expect(cards.nth(1)).to_contain_text("Channel: 149")
    expect(cards.nth(1)).to_contain_text("Country: BD")
    expect(cards.nth(1).get_by_role("button")).to_have_count(1)
    sign_out(page)
    print("PASS 5 GHz for phones in Bangladesh: country, channel and width change together")


def add_own(page, name, key, band=None):
    page.get_by_role("button", name="Add personal Wi-Fi").click()
    box = page.locator("#wifiEditor")
    expect(box.get_by_role("heading")).to_have_text("New personal Wi-Fi")
    expect(box.get_by_label("Security").locator("option")).to_have_count(2)  # Never open.
    if band:
        box.get_by_label("Band").select_option(label=band)
    box.get_by_label("Wi-Fi name").fill(name)
    box.get_by_role("button", name="Apply").click()
    expect(box.get_by_role("status")).to_contain_text("needs a password")
    box.get_by_label("Password", exact=True).fill(key)
    assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
    box.get_by_role("button", name="Apply").click()
    expect(page.locator(".wifi-pending")).to_be_visible(timeout=45000)
    page.locator(".wifi-pending").get_by_role("button", name="Keep new settings").click()
    expect(page.locator(".wifi-pending")).to_be_hidden(timeout=45000)


def own_wifi(page, origin, password):
    sign_in(page, origin, password, 1)
    go(page, "Network")
    part, pending, box = page.locator("#home"), page.locator(".wifi-pending"), page.locator("#wifiEditor")
    cards = part.locator("article")
    expect(cards).to_have_count(1)
    add_own(page, "Owner 5G", "a family password", "5 GHz")
    expect(cards).to_have_count(2)
    expect(cards.nth(1)).to_contain_text("Owner 5G")
    expect(cards.nth(1)).to_contain_text("5 GHz · WPA2 / WPA3")
    expect(page.locator("#wifiList")).not_to_contain_text("Owner 5G")
    # Only the other band is left.
    part.get_by_role("button", name="Add personal Wi-Fi").click()
    assert box.get_by_label("Band").locator("option").all_inner_texts() == ["2.4 GHz"]
    box.get_by_role("button", name="Cancel").click()
    cards.nth(1).get_by_role("button").click()
    expect(box.get_by_label("Band")).to_be_hidden()
    box.get_by_label("Wi-Fi name").fill("Mistake")
    box.get_by_role("button", name="Apply").click()
    expect(cards.nth(1)).to_contain_text("Mistake")
    expect(cards.nth(1).get_by_role("button")).to_be_disabled()
    expect(part.get_by_role("button", name="Add personal Wi-Fi")).to_be_disabled()
    pending.get_by_role("button", name="Go back now").click()
    expect(cards.nth(1)).to_contain_text("Owner 5G")
    sign_out(page)
    expect(cards).to_have_count(0)
    print("PASS personal Wi-Fi: added with a password, one per band, changed and taken back")


def visitors(page, origin, password):
    sign_in(page, origin, password, 1)
    go(page, "Network")
    part, pending, box = page.locator("#guest"), page.locator(".wifi-pending"), page.locator("#guestEditor")
    card = part.locator("article")
    expect(card).to_contain_text("No guest Wi-Fi yet")
    expect(card).to_contain_text("2.4 GHz, 5 GHz (radio switched off)")
    card.get_by_role("button", name="Set up guest Wi-Fi").click()
    box.get_by_label("Wi-Fi name").fill("Visitors")
    box.get_by_role("button", name="Apply").click()
    expect(box.get_by_role("status")).to_have_text("A guest Wi-Fi needs a password.")
    box.get_by_label("Password", exact=True).fill("visitor password")
    assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
    box.get_by_role("button", name="Apply").click()
    expect(pending).to_contain_text("seconds left")
    expect(card).to_contain_text("Visitors")
    expect(card).to_contain_text("Network 10.77.0.0/24")
    expect(card.get_by_role("button")).to_be_disabled()
    pending.get_by_role("button", name="Keep new settings").click()
    expect(part.get_by_role("status")).to_have_text("The new settings are kept.")
    expect(pending).to_be_hidden()
    # A change to another part of the page does not make this one stale.
    edit = page.locator("#wifiList article").first
    edit.get_by_role("button").click()
    page.locator("#wifiEditor").get_by_label("Wi-Fi name").fill("Shop")
    page.locator("#wifiEditor").get_by_role("button", name="Apply").click()
    expect(edit).to_contain_text("Shop")
    pending.get_by_role("button", name="Go back now").click()
    expect(pending).to_be_hidden()
    card.get_by_role("button", name="Edit guest Wi-Fi").click()
    box.get_by_label("Wi-Fi name").fill("Visitors 2")
    box.get_by_label("Guest Wi-Fi is on").uncheck()
    box.get_by_role("button", name="Apply").click()
    expect(card).to_contain_text("Off")
    pending.get_by_role("button", name="Keep new settings").click()
    expect(pending).to_be_hidden()
    sign_out(page)
    expect(card).to_have_count(0)
    print("PASS guest Wi-Fi: set up, password required, kept and switched off")


def plan_restart(page):
    block, status = page.locator("#restart"), page.locator("#restartStatus")
    expect(block).to_be_visible()
    expect(block.get_by_label("Dhaka time")).to_be_hidden()
    block.get_by_label("Schedule").select_option(label="Weekly")
    block.get_by_label("Day", exact=True).select_option(label="Friday")
    block.get_by_label("Dhaka time").fill("05:15")
    assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
    block.get_by_role("button", name="Save plan").click()
    expect(status).to_have_text("The plan is saved.")
    return block, status


def restart(page, origin, password):
    sign_in(page, origin, password, 1)
    open_system(page)
    block, status = plan_restart(page)
    sign_out(page)
    expect(block).to_be_hidden()
    sign_in(page, origin, password, 1)
    open_system(page)
    expect(block.get_by_label("Day", exact=True)).to_have_value("5")
    expect(block.get_by_label("Dhaka time")).to_have_value("05:15")
    card = page.locator("#restartCard")
    card.get_by_role("button", name="Restart now").click()
    box = page.locator("#restartReview")
    box.get_by_role("button", name="Cancel").click()
    expect(box).to_have_count(0)
    card.get_by_role("button", name="Restart now").click()
    box.get_by_role("button", name="Restart", exact=True).click()
    expect(card.get_by_role("status")).to_have_text("The router is restarting.")
    sign_out(page)
    print("PASS restart plan and reviewed restart")


# Every text below root and every ring, with what the eye sees of it.
LOOKS = """root => {
  const out = [], seen = e => e.checkVisibility(), px = text => parseFloat(text) || 0;
  root.querySelectorAll("details").forEach(one => one.open = true);
  const walk = document.createTreeWalker(root, NodeFilter.SHOW_TEXT);
  while (walk.nextNode()) {
    const text = walk.currentNode.data.trim(), at = walk.currentNode.parentElement;
    if (!text || at.closest("header, .preview-head, style, select, button, input") || !seen(at)) continue;
    const s = getComputedStyle(at);
    out.push([text, px(s.fontSize), s.fontWeight, s.color, at.closest("dt, dd") ? s.borderTopWidth : ""]);
  }
  for (const one of root.querySelectorAll(".trip circle")) {
    const s = getComputedStyle(one);
    out.push([`ring ${out.filter(row => row[0].startsWith("ring")).length}`, px(s.strokeWidth), s.fill, s.stroke, ""]);
  }
  return out;
}"""


def twin(page):
    """The panel draws the customer pages with its own styles: each text has the size, weight and colour of the real page."""
    count = 0
    with page.context.browser.new_context(viewport={"width": 390, "height": 900}, bypass_csp=True) as context:
        real = context.new_page()
        for sample in range(25):
            html = page.evaluate("sample => readSample(sample, false)", sample)
            real.set_content(re.sub(r"<meta http-equiv=.?refresh[^>]*>", "", html), wait_until="commit")
            want = real.locator("main").evaluate(LOOKS)
            box = page.evaluate_handle("""html => {
              const box = document.createElement("div");
              box.append(portalCopy(portalMain(html)));
              return document.body.appendChild(box);
            }""", html)
            shown = box.evaluate(LOOKS)
            box.evaluate("box => box.remove()")
            have = {}
            for text, *look in shown:
                have.setdefault(text, []).append(look)
            for text, *look in want:
                close = [one for one in have.get(text, []) if abs(one[0] - look[0]) <= 1 and one[1:] == look[1:]]
                assert close, (sample, text, look, have.get(text))
                count += 1
    assert count > 200, count


def preview(page, origin, password):
    """The owner reads the customer's page. Text stays text."""
    sign_in(page, origin, password, 1)
    manage(page.locator("article"), "Portal preview")
    box = page.locator("#portalPreview")
    shown = box.locator(".portal-page")
    expect(shown).to_contain_text("মাসিক বিল")
    expect(shown).to_contain_text(NAME)
    expect(shown.locator("section strong")).to_contain_text("৳")
    # The bill opens inside the ticket, the way to pay below it.
    expect(shown.locator("dd").first).to_be_hidden()
    shown.locator(".ticket summary").click()
    expect(shown.locator("dd").first).to_be_visible()
    expect(shown.locator("dd").first).to_have_text(NAME)
    expect(shown.locator(".preview-author")).to_have_text("Developed by Tanvirul Islamdevtanvirul.com")
    # The picture of the page, as shapes and backgrounds.
    expect(shown.locator(".preview-head .sky")).to_be_visible()
    shown.locator(":scope > details > summary").click()
    assert not shown.locator("a, form, button, input, script, style, img").count()
    assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
    box.get_by_role("button", name="Close").click()
    expect(box).to_have_count(0)
    twin(page)
    sign_out(page)
    print("PASS portal preview in the panel, each text with the looks of the real page")


def console(page, origin, password):
    sign_in(page, origin, password, 1)
    open_system(page)
    block, box = page.locator("#console"), page.locator("#consoleReview")
    expect(block.locator("h2")).to_have_text("Kahaf mode")
    block.get_by_role("button", name="Switch to plain OpenWrt").click()
    expect(box).to_contain_text("also blocked, expired and unregistered ones")
    box.get_by_role("button", name="Cancel").click()
    expect(block.locator("h2")).to_have_text("Kahaf mode")
    block.get_by_role("button", name="Switch to plain OpenWrt").click()
    box.get_by_role("button", name="Switch now").click()
    expect(block.locator("h2")).to_have_text("Plain OpenWrt mode")
    expect(block).to_contain_text("Customer rules are paused")
    assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
    block.get_by_role("button", name="Switch to Kahaf mode").click()
    expect(box.get_by_role("status")).to_contain_text("5 devices on the network now are not registered")
    box.get_by_role("button", name="Switch now").click()
    expect(block.locator("h2")).to_have_text("Kahaf mode")
    sign_out(page)
    expect(block).to_be_hidden()
    print("PASS plain OpenWrt mode and back, each after a review")


def reach(page, origin, password):
    sign_in(page, origin, password, 1)
    go(page, "Network")
    part = page.locator("#reach")
    status, route = part.get_by_role("status"), part.locator("li")
    expect(part).to_contain_text("Off.")
    expect(route).to_have_count(0)
    part.get_by_role("button", name="Turn on").click()
    expect(status).to_have_text("Saved.", timeout=45000)
    expect(route).to_have_text(["Destination: 10.66.4.0/22", "Via: 10.99.0.1"])
    assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
    page.reload()
    go(page, "Network")
    expect(route).to_have_count(2)
    part.get_by_role("button", name="Turn off").click()
    expect(status).to_have_text("Saved.", timeout=45000)
    expect(route).to_have_count(0)
    sign_out(page)
    expect(part).to_be_hidden()
    print("PASS customer routers from outside: turned on with the route to enter, and off")


def line(page, origin, password):
    sign_in(page, origin, password, 1)
    open_system(page)
    block = page.locator("#line")
    down, up, status = block.get_by_label("Download, Mbit/s"), block.get_by_label("Upload, Mbit/s"), block.get_by_role("status")
    expect(down).to_have_value("0")
    expect(block.get_by_text("They are not installed.")).to_be_hidden()
    down.fill("9.5")
    block.get_by_role("button", name="Save").click()
    expect(status).to_have_text("Use whole numbers from 0 to 9999.")
    down.fill("90")
    up.fill("45")
    block.get_by_role("button", name="Save").click()
    expect(status).to_contain_text("Saved. The state is shown above the customer list.")
    assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
    sign_out(page)
    expect(block).to_be_hidden()
    print("PASS speed for all customers saved from the System page")


def usage_cleanup(page, origin, password):
    sign_in(page, origin, password, 1)
    open_system(page)
    block, box = page.locator("#keep"), page.locator("dialog")
    expect(block.get_by_label("Keep")).to_be_hidden()  # No root helper runs here.
    block.get_by_role("button", name="Delete by date").click()
    expect(box).to_contain_text("Deletes daily download and upload totals for good.")
    box.get_by_role("button", name="Review", exact=True).click()
    expect(box).to_contain_text("Choose a date up to")
    box.get_by_label("Up to and including").fill("2025-01-09")
    box.get_by_role("button", name="Review", exact=True).click()
    expect(box).to_contain_text("There is no data usage to delete in this range.")
    box.get_by_label("Up to and including").fill("2025-01-12")
    box.get_by_role("button", name="Review", exact=True).click()
    expect(box).to_contain_text("2 days with records from 2 customers · 10/01/2025 – 11/01/2025")
    expect(box).to_contain_text("This cannot be undone.")
    assert box.evaluate("el => el.scrollWidth <= el.clientWidth")
    box.get_by_role("button", name="Delete usage of 2 days").click()
    expect(page.locator("#message")).to_have_text("Data usage of 2 days deleted.")
    sign_out(page)
    print("PASS data usage deleted by date after a review")


def keep_history(page):
    block = page.locator("#keep")
    expect(block.get_by_label("Keep")).to_have_value("0")
    block.get_by_label("Keep").select_option(label="2 years")
    block.get_by_role("button", name="Change").click()
    box = page.locator("#keepReview")
    expect(box).to_contain_text("older than 24 full months are deleted for good")
    box.get_by_role("button", name="Cancel").click()
    expect(box).to_have_count(0)
    block.get_by_role("button", name="Change").click()
    box.get_by_role("button", name="Delete older records").click()
    expect(block.get_by_role("status")).to_have_text("Saved.")
    expect(block.get_by_label("Keep")).to_have_value("24")
    assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
    return block


def history(page, origin, password):
    sign_in(page, origin, password, 1)
    open_system(page)
    block = keep_history(page)
    sign_out(page)
    expect(block).to_be_hidden()
    print("PASS usage history: consequence shown before it is saved")


def dhcp(page, origin, password):
    sign_in(page, origin, password, 1)
    go(page, "Network")
    card, pending = page.locator("#dhcpList article"), page.locator(".wifi-pending")
    expect(card).to_have_count(1)
    expect(card).to_contain_text("Router 10.66.4.1/23")
    expect(card).to_contain_text("10.66.4.20 to 10.66.5.63 · 300 addresses")
    card.get_by_role("button").click()
    box = page.locator("#dhcpEditor")
    box.get_by_label("Start at number").fill("400")
    expect(box).to_contain_text("at most 510")
    box.get_by_role("button", name="Apply").click()
    expect(box).to_be_visible()
    box.get_by_label("Start at number").fill("10")
    expect(box).to_contain_text("Devices get 10.66.4.10 to 10.66.5.53.")
    box.get_by_label("Lease time").select_option(label="1 d")
    assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
    box.get_by_role("button", name="Apply").click()
    expect(pending).to_be_visible()
    expect(card).to_contain_text("lease 1 d")
    pending.get_by_role("button", name="Go back now").click()
    expect(page.locator("#dhcpStatus")).to_have_text("The earlier settings are back.")
    expect(pending).to_be_hidden()
    expect(card).to_contain_text("lease 2 h")
    sign_out(page)
    expect(card).to_have_count(0)
    print("PASS network page: address range, limits and return")


def uplink(page, origin, password):
    sign_in(page, origin, password, 1)
    go(page, "Network")
    card, pending, status = page.locator("#uplink article"), page.locator(".wifi-pending"), page.locator("#uplinkStatus")
    expect(card).to_contain_text("Automatic (DHCP)")
    expect(card).to_contain_text("Has an address: 100.64.7.9")
    expect(card).to_contain_text("DNS: 9.9.9.9")
    expect(card).to_contain_text("MAC address: 02:00:00:00:00:aa")
    edit = card.get_by_role("button", name="Edit internet connection")
    edit.click()
    box = page.locator("#uplinkEditor")
    expect(box.get_by_label("User name")).to_be_hidden()
    box.get_by_label("Connection type").select_option(label="PPPoE")
    expect(box.get_by_label("Gateway")).to_be_hidden()
    box.get_by_label("User name").fill("home@isp")
    apply = box.get_by_role("button", name="Apply")
    apply.click()
    expect(box).to_contain_text("Enter the PPPoE password from the provider.")
    box.get_by_label("Password").fill("secret from isp")
    box.get_by_label("MAC address for the provider").fill("03:11:22:33:44:55")
    apply.click()
    expect(box).to_contain_text("The second digit must be even.")
    box.get_by_label("MAC address for the provider").fill("02-11-22-33-44-55")
    box.get_by_label("VLAN number").fill("4095")
    apply.click()
    expect(box).to_contain_text("between 1 and 4094")
    box.get_by_label("VLAN number").fill("35")
    assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
    apply.click()
    expect(pending).to_be_visible()
    expect(pending).to_contain_text("a website opens")
    expect(card).to_contain_text("User name: home@isp")
    expect(card).to_contain_text("set here")
    expect(card).to_contain_text("VLAN: 35")
    expect(edit).to_be_disabled()
    assert "secret from isp" not in page.content()
    pending.get_by_role("button", name="Go back now").click()
    expect(status).to_have_text("The earlier settings are back.")
    expect(pending).to_be_hidden()
    edit.click()
    box.get_by_label("Connection type").select_option(label="Fixed address")
    box.get_by_label("Address", exact=True).fill("10.66.5.9")
    box.get_by_label("Gateway").fill("10.66.6.1")
    apply.click()
    expect(box).to_contain_text("must be two different addresses in the same network")
    box.get_by_label("Gateway").fill("10.66.5.1")
    apply.click()
    expect(status).to_contain_text("may overlap another network")
    expect(card).to_contain_text("Automatic (DHCP)")
    sign_out(page)
    expect(page.locator("#uplink")).to_be_hidden()
    print("PASS network page: internet connection, checks and return")


def guest_uplink(page, origin, password):
    """In the guest: the real uci. The network reload is recorded."""
    sign_in(page, origin, password, 1)
    go(page, "Network")
    card, pending = page.locator("#uplink article"), page.locator(".wifi-pending")
    expect(card).to_contain_text("DNS: 9.9.9.9")
    box = page.locator("#uplinkEditor")
    for kind, fields in (("PPPoE", {"User name": "home@isp", "Password": 'new "$(id)" key;', "First DNS server": "",
                                    "MAC address for the provider": "02:11:22:33:44:55", "VLAN number": "35"}),
                         ("Fixed address", {"Address": "203.0.113.10", "Gateway": "203.0.113.1",
                                            "First DNS server": "1.1.1.1", "Second DNS server": "8.8.8.8",
                                            "MAC address for the provider": ""})):
        card.get_by_role("button", name="Edit internet connection").click()
        box.get_by_label("Connection type").select_option(label=kind)
        for name, value in fields.items():
            box.get_by_label(name, exact=True).fill(value)
        box.get_by_role("button", name="Apply").click()
        expect(pending).to_be_visible(timeout=45000)
        expect(card).to_contain_text(kind)
        if kind == "PPPoE":
            pending.get_by_role("button", name="Keep new settings").click()
            expect(pending).to_be_hidden()
    sign_out(page)
    print("PASS internet connection changed from the browser")


def guest_dhcp(page, origin, password):
    """In the guest: the real uci. The dnsmasq reload is recorded."""
    sign_in(page, origin, password, 1)
    go(page, "Network")
    card, pending = page.locator("#dhcpList article"), page.locator(".wifi-pending")
    expect(card).to_have_count(1)
    expect(card).to_contain_text("Router 10.23.2.1/24")
    for start, keep in (("40", True), ("60", False)):
        card.get_by_role("button").click()
        box = page.locator("#dhcpEditor")
        box.get_by_label("Start at number").fill(start)
        box.get_by_label("Lease time").select_option(label="30 min")
        box.get_by_role("button", name="Apply").click()
        expect(pending).to_be_visible(timeout=45000)
        expect(card).to_contain_text("10.23.2." + start)
        if keep:
            pending.get_by_role("button", name="Keep new settings").click()
            expect(pending).to_be_hidden()
    sign_out(page)
    print("PASS customer addresses changed from the browser")


def guest_radio(page, pending):
    card, box = page.locator("#radio article"), page.locator("#radioEditor")
    expect(card).to_have_count(1)
    expect(card).to_contain_text("Power: 23 dBm")
    card.get_by_role("button").click()
    for label, choice in (("Channel", "6"), ("Mode", "Wi-Fi 6 (ax), 40 MHz"), ("Power", "High, as much as allowed")):
        box.get_by_label(label).select_option(label=choice)
    box.get_by_role("button", name="Apply").click()
    expect(pending).to_be_visible(timeout=45000)
    expect(card).to_contain_text("Channel: 6")
    expect(card).to_contain_text("High, as much as allowed")
    pending.get_by_role("button", name="Keep new settings").click()
    expect(pending).to_be_hidden()


def guest_visitors(page, origin, password):
    """In the guest: the real uci. The services only record their reload."""
    sign_in(page, origin, password, 1)
    go(page, "Network")
    card, pending = page.locator("#guest article"), page.locator(".wifi-pending")
    expect(card).to_contain_text("Possible · 2.4 GHz")
    for name, key, answer in (("অতিথি", 'visitor "$(id)"', "Keep new settings"), ("Unwanted", "", "Go back now")):
        card.get_by_role("button").click()
        box = page.locator("#guestEditor")
        box.get_by_label("Wi-Fi name").fill(name)
        box.get_by_label("Password", exact=True).fill(key)
        box.get_by_role("button", name="Apply").click()
        expect(pending).to_be_visible(timeout=45000)
        expect(card).to_contain_text(name)
        expect(card).to_contain_text("Network 10.77.0.0/24")
        pending.get_by_role("button", name=answer).click()
        expect(pending).to_be_hidden(timeout=45000)
    expect(card).to_contain_text("অতিথি")
    expect(page.locator("#home article")).to_have_count(1)
    add_own(page, "বাসা", 'family "$(id)"')
    expect(page.locator("#home article")).to_have_count(2)
    expect(page.get_by_role("button", name="Add personal Wi-Fi")).to_be_hidden()  # This router has one band.
    part = page.locator("#reach")
    part.get_by_role("button", name="Turn on").click()
    expect(part.get_by_role("status")).to_have_text("Saved.", timeout=45000)
    expect(part.locator("li")).to_have_text(["Destination: 10.23.2.0/23", "Via: 10.99.0.1"])
    sign_out(page)
    print("PASS guest and personal Wi-Fi set up from the browser")


def guest_wifi(page, origin, password):
    """In the guest: the real uci. There is no radio, so the wifi command is recorded."""
    sign_in(page, origin, password, 1)
    go(page, "Network")
    section = page.locator("#wifi")
    card, pending = section.locator(".nearby-list").first.locator("article"), section.locator(".wifi-pending")
    expect(card).to_have_count(1)
    for name, security, key in (("গ্রাহক 1", "1", 'new "$(id)" key;'), ("Unconfirmed", "0", "")):
        card.get_by_role("button").click()
        box = page.locator("#wifiEditor")
        box.get_by_label("Wi-Fi name").fill(name)
        box.get_by_label("Security").select_option(security)
        if key:
            box.get_by_label("Password", exact=True).fill(key)
            box.get_by_label("Keep devices on this Wi-Fi apart").check()
        box.get_by_role("button", name="Apply").click()
        expect(pending).to_be_visible(timeout=45000)
        expect(card).to_contain_text(name)
        if key:
            pending.get_by_role("button", name="Keep new settings").click()
            expect(pending).to_be_hidden()
            guest_radio(page, pending)
    sign_out(page)
    print("PASS customer Wi-Fi changed from the browser")


def firmware(page, origin, password):
    """A new firmware is chosen, sent, tested and written without LuCI."""
    end = b'{"supported_devices":["cudy,wr3000s-v1"],"version":{"dist":"OpenWrt"}}'
    data = bytes(range(256)) * 24000 + end
    name = "kahaf-os-99.0.0-r1-cudy_wr3000s-v1-sysupgrade.bin"
    file = lambda title=name, body=data: {"name":title, "mimeType":"application/octet-stream", "buffer":body}
    sign_in(page, origin, password, 1)
    go(page, "Firmware update")
    view, choose = page.locator("#update"), page.get_by_label("Firmware file")
    send = view.get_by_role("button", name="Send to the router and test")
    expect(view).to_contain_text("Installed now")
    expect(send).to_be_hidden()
    for title, body in (("openwrt-cudy_wr3000s-v1-sysupgrade.bin", data), (name, data[:-60]), (name.replace("v1-", "v1-ubootmod-"), data)):
        choose.set_input_files(file(title, body))
        expect(view.locator(".check-steps .bad").first).to_be_visible()
        expect(send).to_be_hidden()
    choose.set_input_files(file())
    expect(view).to_contain_text("The name says Kahaf OS 99.0.0.")
    view.get_by_label("Published SHA-256").fill("0" * 64)
    view.get_by_label("Published SHA-256").blur()
    expect(send).to_be_hidden()
    view.get_by_label("Published SHA-256").fill(hashlib.sha256(data).hexdigest())
    view.get_by_label("Published SHA-256").blur()
    expect(send).to_be_visible()
    said = view.locator(".flash [role=status]")
    view.get_by_label("Panel password").fill("not the password")
    send.click()
    expect(said).to_contain_text("Password not accepted", timeout=15000)
    assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
    view.get_by_label("Panel password").fill(password)
    send.click()
    box = page.locator("#flashReview")
    expect(box).to_contain_text("Write Kahaf OS 99.0.0?", timeout=30000)
    expect(said).to_have_text("The router tested the file. It is in order.")
    assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
    box.get_by_role("button", name="Write now").click()
    expect(box).to_contain_text("The router writes the firmware now.", timeout=15000)
    page.wait_for_timeout(4000)
    print("PASS firmware chosen, sent, tested and written from the panel")


def system_absent(page, origin, password):
    sign_in(page, origin, password, 1)
    section = open_system(page)
    expect(page.locator("#systemStatus")).to_contain_text('In LuCI open Services → Kahaf OS, tick "System page" under "What runs"')
    expect(section.locator("article")).to_have_count(0)
    sign_out(page)


def readonly(page, origin, password):
    """The default panel reads the same store and offers no writes."""
    sign_in(page, origin, password, 1)
    card = page.locator("article")
    expect(card.locator("h2")).to_have_text(NAME)
    unfold(card).get_by_role("button", name="Devices · 1 / 2").click()
    expect(card.locator("code")).to_have_text(MAC)
    expect(page.locator("#directory")).to_contain_text("Read only.")
    expect(page.get_by_role("button", name="Add customer")).to_have_count(0)
    assert page.evaluate("""async () => (await fetch('/api/customer-review', {method:'POST',
        body:'0,0,0,500,20300101,5,,x', headers:{'Content-Type':'application/octet-stream'}})).status""") == 400
    sign_out(page)
    print("PASS read-only panel after billing is switched off")
