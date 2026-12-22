"""Browser steps for the packaged billing panel. Synthetic records only.

Used by the namespace test and by the installed-package guest. Each step
starts and ends signed out, so the caller can stop or replace services
between steps.
"""
import base64
import hashlib
import shutil
import subprocess
from contextlib import contextmanager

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
    expect(page.locator("#directory")).to_be_visible()
    expect(page.locator("article")).to_have_count(customers)
    expect(page.locator("#more")).to_be_hidden()


def sign_out(page):
    page.locator("#exit").click()
    expect(page.locator("#login")).to_be_visible()
    assert not page.context.cookies() and not page.locator("article").count()


def confirm(page):
    dialog = page.locator("dialog")
    dialog.get_by_role("button", name="Review details").click()
    dialog.get_by_role("button", name="Confirm", exact=True).click()
    expect(dialog).to_have_count(0)


def write(page, origin, password):
    """Create an account, bind a device, save rates and record a payment."""
    sign_in(page, origin, password, 0)
    expect(page.locator("#scope")).to_contain_text("does not change customer internet access")
    expect(page.locator("#traffic")).to_contain_text("Data usage collection is not running.")
    expect(page.locator("#traffic")).not_to_contain_text("Earlier records")
    # Nothing that this package cannot do is offered as a working control.
    for absent in ("Backup", "Compare backups", "Data usage"):
        expect(page.get_by_role("button", name=absent, exact=True)).to_have_count(0)
    status = """async route => (await fetch('/api/' + route, {method:'POST', body:'01',
        headers:{'Content-Type':'application/octet-stream'}})).status"""
    for route in ("ledger-stage", "pair-review", "change", "setup"):
        assert page.evaluate(status, route) == 400, route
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
    card.get_by_role("button", name="Add device").click()
    dialog.get_by_label("New MAC address").fill(MAC)
    confirm(page)
    card.get_by_role("button", name="Devices · 1 / 2").click()
    expect(card.locator("code")).to_have_text(MAC)
    expect(card.get_by_text("View usage")).to_have_count(0)
    card.get_by_role("button", name="Speed limits").click()
    expect(dialog).to_contain_text("does not apply speed limits on the router")
    dialog.get_by_label("Download", exact=True).select_option("20")
    confirm(page)
    card.get_by_role("button", name="Billing history", exact=True).click()
    card.get_by_label("Amount", exact=True).fill("1000")
    card.get_by_label("Payment method").select_option("bKash")
    card.get_by_label("Reference").fill("TEST-1")
    card.get_by_role("button", name="Review payment", exact=True).click()
    card.get_by_role("button", name="Confirm", exact=True).click()
    expect(page.locator("#message")).to_contain_text("Payment saved")
    expect(card.locator(".billing")).to_contain_text("৳1000 · Months added 2")
    assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
    box = open_backups(page)
    expect(box).to_contain_text("No backups yet.")
    box.get_by_role("button", name="Create backup").click()
    expect(box).to_contain_text("Backup saved.")
    expect(box.get_by_role("button", name="Review backup 1")).to_be_visible()
    assert box.evaluate("el => el.scrollWidth <= el.clientWidth")
    box.get_by_role("button", name="Close").click()
    sign_out(page)
    # The reports exist now, but never without a session.
    for route in ("usage", "usage-status"):
        assert page.evaluate(status, route) == 403, route
    print("PASS packaged writer: customer, device, rates and payment")


def open_backups(page):
    page.get_by_role("button", name="Backups", exact=True).click()
    box = page.locator("dialog")
    expect(box.get_by_role("button", name="Create backup")).to_be_enabled()
    return box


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
    card.get_by_role("button", name="Billing history", exact=True).click()
    expect(card.locator(".billing")).to_contain_text(ledger)
    page.get_by_role("button", name="Payment history").click()
    expect(page.locator(".receipt small")).to_contain_text(status)


def reverse(page, origin, password):
    """Require committed records after a killed writer, then undo the payment."""
    sign_in(page, origin, password, 1)
    card = page.locator("article")
    expect(card.locator("h2")).to_have_text(NAME)
    card.get_by_role("button", name="Speed limits").click()
    expect(page.locator("dialog").get_by_label("Download", exact=True)).to_have_value("20")
    page.locator("dialog").get_by_role("button", name="Close").click()
    card.get_by_role("button", name="Billing history", exact=True).click()
    expect(card.locator(".billing")).to_contain_text("Payment · #1")
    card.get_by_label("Transactions").select_option("undo")
    card.get_by_role("button", name="Review payment", exact=True).click()
    card.get_by_role("button", name="Confirm", exact=True).click()
    expect(page.locator("#message")).to_contain_text("Receipt #2")
    page.get_by_role("button", name="Payment history").click()
    receipts = page.locator(".receipts")
    expect(receipts).to_contain_text("Reversed")
    expect(receipts).to_contain_text("bKash · TEST-1")
    expect(receipts).to_contain_text("Collected this month ৳0")
    restore(page, origin, password, "backup 1", "Payment · #1", "Recorded")
    restore(page, origin, password, "before last restore", "Reversal · #2", "Reversed")
    sign_out(page)
    print("PASS backup restore, sign-out and return to the replaced records")
    print("PASS packaged writer: retained records, reversal and receipt history")


def usage(page, origin, password, up=1234567890, down=9876543210):
    """Saved readings appear with exact bytes and an honest incomplete day."""
    sign_in(page, origin, password, 1)
    note = page.locator("#traffic")
    expect(note).to_contain_text("Collecting data usage for 1 device.")
    expect(note).to_contain_text("Last saved")
    page.get_by_role("button", name="Data usage", exact=True).click()
    report = page.locator(".usage [aria-live]")
    whole = f"{up + down} bytes"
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


def usage_replaced(page, origin, password):
    usage(page, origin, password, 5, 7)


def usage_busy(page, origin, password):
    """A locked store delays a report. It never ends the session or billing."""
    sign_in(page, origin, password, 1)
    page.get_by_role("button", name="Data usage", exact=True).click()
    expect(page.locator(".usage [aria-live]")).to_contain_text("Report unavailable. Reopen to refresh.")
    page.get_by_role("button", name="Billing history", exact=True).click()
    expect(page.locator(".billing")).to_contain_text("Reversal")
    sign_out(page)
    print("PASS busy usage records leave billing available")


def usage_absent(page, origin, password):
    """No trusted store: say why, offer no report and invent nothing."""
    sign_in(page, origin, password, 1)
    note = page.locator("#traffic")
    expect(note).to_contain_text("Flow offloading is on")
    expect(note).to_contain_text("No usage records available yet.")
    expect(page.get_by_role("button", name="Data usage", exact=True)).to_have_count(0)
    note.get_by_role("button").click()
    expect(note.get_by_role("button")).to_be_enabled()
    sign_out(page)
    print("PASS missing or unsafe usage records are not shown")


def readonly(page, origin, password):
    """The default panel reads the same store and offers no writes."""
    sign_in(page, origin, password, 1)
    card = page.locator("article")
    expect(card.locator("h2")).to_have_text(NAME)
    card.get_by_role("button", name="Devices · 1 / 2").click()
    expect(card.locator("code")).to_have_text(MAC)
    expect(page.locator("#directory")).to_contain_text("READ ONLY")
    expect(page.get_by_role("button", name="Add customer")).to_have_count(0)
    assert page.evaluate("""async () => (await fetch('/api/customer-review', {method:'POST',
        body:'0,0,0,500,20300101,5,,x', headers:{'Content-Type':'application/octet-stream'}})).status""") == 400
    sign_out(page)
    print("PASS read-only panel after billing is switched off")
