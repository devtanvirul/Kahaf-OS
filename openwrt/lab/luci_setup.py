"""The owner's way through the first setup: LuCI, certificate, code, panel."""
import hashlib
import json
import os
import re
import shutil
import socket
import ssl
import subprocess
import tempfile
import urllib.request

from playwright.sync_api import expect


def field(page, name):
    return page.locator(f'[id="widget.cbid.kahaf.main.{name}"]')


def switch_on(page, name):
    """LuCI gives its checkboxes random ids. The row around them has a fixed one."""
    box = page.locator(f'[id="cbi-kahaf-main-{name}"] input[type="checkbox"]')
    expect(box).to_have_count(1)
    expect(page.locator(f'[id="cbi-kahaf-main-{name}"]')).to_be_visible()
    box.evaluate("box => { if (!box.checked) box.click(); }")
    expect(box).to_be_checked()


def refused(page, base):
    """Without a LuCI session the helper answers nobody."""
    body = [{"jsonrpc": "2.0", "id": 1, "method": "call", "params": ["0" * 32, "kahaf", name, {}]}
            for name in ("status", "certificate", "renew", "password", "recover", "cancel", "join", "leave", "remote", "luci_on", "luci_off", "trust", "distrust")]
    body += [{"jsonrpc": "2.0", "id": 1, "method": "call", "params": ["0" * 32, "kahaf-drive", name, {}]}
             for name in ("status", "prepare", "save", "now", "off", "inspect", "drop", "restore")]
    seen = 0
    for path in ("/ubus", "/cgi-bin/luci/admin/ubus"):
        r = page.request.post(base + path, data=json.dumps(body), headers={"Content-Type": "application/json"})
        if r.status in (403, 404):
            continue
        answers = r.json()
        assert len(answers) == len(body) and all("result" not in one or one["result"] == [6] for one in answers), answers
        seen += 1
    print("PASS setup calls refused without a LuCI session on", seen, "ways")


def customer_network(page, steps):
    """A network for customers out of one socket and the radio that is on."""
    make = steps.get_by_role("button", name="Create customer network")
    # A second tab that nobody looks at. What it knows gets old below.
    older = page.context.new_page()
    older.goto(page.url)
    late = older.locator("#kahaf-steps").get_by_role("button", name="Create customer network")
    expect(late).to_be_visible(timeout=30000)
    make.click()
    dialog = page.locator("#modal_overlay .modal")
    expect(dialog).to_contain_text("Router address there: 10.66.1.1.")
    expect(dialog.locator("[data-port]")).to_have_count(3)
    create = dialog.get_by_role("button", name="Create and apply")
    create.click()
    expect(page.locator("#kahaf-customer-info")).to_have_text("Choose at least one socket or a Wi-Fi name.")
    dialog.locator('[data-port="lan2"]').check(force=True)
    page.locator("#kahaf-customer-ssid").fill("Shop <b>1</b>")
    page.locator("#kahaf-customer-key").fill("short")
    create.click()
    expect(page.locator("#kahaf-customer-info")).to_contain_text("8 to 63")
    page.locator("#kahaf-customer-key").fill('long "enough" 1')
    create.click()
    # LuCI applies, asks the router again and reloads the page.
    expect(make).to_have_count(0, timeout=60000)
    expect(field(page, "customer_address")).to_have_value("10.66.1.1", timeout=60000)
    page.wait_for_load_state("networkidle")
    steps.get_by_role("button", name="Change customer sockets").click()
    expect(dialog.locator('[data-port="lan2"]')).to_be_checked()
    dialog.locator('[data-port="lan1"]').check(force=True)
    dialog.locator('[data-port="lan2"]').uncheck(force=True)
    dialog.get_by_role("button", name="Apply").click()
    expect(dialog.locator("[data-port]")).to_have_count(0)
    # The page comes back without the dialog when the router has answered.
    page.wait_for_event("load", timeout=60000)
    expect(steps).to_contain_text("Networks", timeout=60000)
    page.wait_for_load_state("networkidle")
    late.click(timeout=30000)
    expect(older.locator("#modal_overlay .modal")).to_contain_text("The customer network exists already.", timeout=30000)
    expect(older.locator("[data-port]")).to_have_count(0)
    older.close()
    print("PASS an older LuCI tab cannot move the sockets back")
    print("PASS customer network from LuCI: one socket and one Wi-Fi moved, applied and confirmed")


def reached(source):
    """LuCI's port at the tunnel's address, from one side of the router."""
    try:
        socket.create_connection(("10.99.0.1", 8444), timeout=5, source_address=(source, 0)).close()
        return True
    except OSError:
        return False


def luci_outside(page, steps, chrome, root):
    """The owner's phone in the tunnel opens LuCI and closes it from there."""
    assert not reached("10.99.0.2")
    dialog = page.locator("#modal_overlay .modal")
    steps.get_by_role("button", name="Open LuCI from outside").click(timeout=60000)
    expect(dialog).to_contain_text("Apply unchecked")
    dialog.get_by_role("button", name="Open LuCI from outside").click()
    link = page.locator("#kahaf-luci")
    expect(link).to_have_attribute("href", "https://10.99.0.1:8444/", timeout=60000)
    # LuCI hides a closed dialog and keeps it in the page.
    expect(page.locator("body.modal-overlay-active")).to_have_count(0)
    ways = {source: reached(source) for source in ("10.99.0.2", "10.23.2.2", "10.23.1.2")}
    assert ways == {"10.99.0.2": True, "10.23.2.2": False, "10.23.1.2": False}, ways
    # Never without encryption. The server may close or just stay silent.
    with socket.create_connection(("10.99.0.1", 8444), timeout=5, source_address=("10.99.0.2", 0)) as plain:
        plain.sendall(b"GET /cgi-bin/luci HTTP/1.0\r\n\r\n")
        try:
            assert b"HTTP/" not in plain.recv(64)
        except (ConnectionError, TimeoutError):
            pass
    pem = ssl.get_server_certificate(("10.99.0.1", 8444), timeout=10)
    assert pem == ssl.get_server_certificate(("10.99.0.1", 8443), timeout=10)
    phone = chrome(pem)
    far = phone.new_page(viewport={"width": 390, "height": 844})
    far.set_default_timeout(30000)
    far.goto("https://10.99.0.1:8444/")
    far.wait_for_url("**/cgi-bin/luci/**")
    far.goto("https://10.99.0.1:8444/cgi-bin/luci/admin/services/kahaf")
    far.locator('[name="luci_password"]').fill(root)
    far.locator('[name="luci_password"]').press("Enter")
    there = far.locator("#kahaf-steps")
    expect(there).to_contain_text("Running at https://10.99.0.1:8444/", timeout=60000)
    session = [one for one in far.context.cookies() if one["name"].startswith("sysauth")]
    assert session and all(one["secure"] and one["httpOnly"] for one in session), [one["name"] for one in session]
    # A change with LuCI's own confirmation, all through the tunnel.
    field(far, "wan").select_option("kwan")
    far.locator(".cbi-page-actions .cbi-button-apply").click()
    far.wait_for_event("load", timeout=60000)
    expect(field(far, "wan")).to_have_value("kwan", timeout=60000)
    far.wait_for_load_state("networkidle")
    there.get_by_role("button", name="Turn off").last.click()
    expect(link).to_have_count(0, timeout=60000)
    assert not reached("10.99.0.2")
    phone.close()
    expect(steps.get_by_role("button", name="Open LuCI from outside")).to_be_enabled(timeout=60000)
    print("PASS LuCI from outside: signed in and changed a setting through the tunnel only, refused for customers, turned off from there")


def no_warnings(page, steps, ip):
    """One file on the owner's device, and Chrome opens both panels without a word."""
    dialog = page.locator("#modal_overlay .modal")
    link = page.locator("#kahaf-authority")
    homes = [f"https://{ip}:8443/", "https://10.99.0.1:8443/"]
    steps.get_by_role("button", name="Stop the warnings").click(timeout=60000)
    expect(dialog).to_contain_text(f"can vouch for {ip} and 10.99.0.1 and for nothing else")
    dialog.get_by_role("button", name="Stop the warnings").click()
    expect(link).to_have_attribute("href", homes[0] + "kahaf-ca.crt", timeout=60000)
    expect(page.locator("body.modal-overlay-active")).to_have_count(0)
    expect(steps).not_to_contain_text("[object")
    expect(page.locator("#kahaf-panel")).to_be_visible(timeout=60000)
    expect(page.locator("#kahaf-remote")).to_be_visible(timeout=60000)
    expect(steps).not_to_contain_text("Not running yet", timeout=60000)
    # The owner compares the fingerprint by eye. Here nothing is known yet, like on a new device.
    blind = urllib.request.build_opener(urllib.request.ProxyHandler({}), urllib.request.HTTPSHandler(context=ssl._create_unverified_context()))
    pem = blind.open(link.get_attribute("href"), timeout=20).read().decode()
    fingerprint = hashlib.sha256(ssl.PEM_cert_to_DER_cert(pem)).hexdigest().upper()
    expect(steps).to_contain_text(":".join(re.findall("..", fingerprint)))
    with tempfile.TemporaryDirectory() as device:
        store = os.path.join(device, ".pki/nssdb")
        os.makedirs(store)
        file = os.path.join(device, "kahaf-ca.crt")
        with open(file, "w") as out:
            out.write(pem)

        def opens():
            """What a Chrome of that device says to both addresses."""
            browser = page.context.browser.browser_type.launch(
                executable_path=shutil.which("google-chrome"), args=["--no-proxy-server"], env={**os.environ, "HOME": device})
            seen = []
            for home in homes:
                tab = browser.new_page()
                try:
                    tab.goto(home, timeout=30000)
                    expect(tab.locator("#login #password")).to_be_visible(timeout=30000)
                    seen.append("open")
                except Exception as problem:
                    seen.append(re.search("ERR_[A-Z_]+|$", str(problem)).group() or repr(problem))
            browser.close()
            return seen

        subprocess.run(["certutil", "-d", "sql:" + store, "-N", "--empty-password"], check=True, timeout=30)
        assert opens() == ["ERR_CERT_AUTHORITY_INVALID"] * 2
        subprocess.run(["certutil", "-d", "sql:" + store, "-A", "-t", "C,,", "-n", "Kahaf", "-i", file], check=True, timeout=30)
        seen = opens()
        assert seen == ["open"] * 2, seen
        # New certificates, as at a renewal. The device notices nothing.
        before = ssl.get_server_certificate((ip, 8443), timeout=10)
        steps.get_by_role("button", name="Renew certificate").first.click()
        dialog.get_by_role("button", name="Renew certificate").click()
        expect(page.locator("body.modal-overlay-active")).to_have_count(0, timeout=60000)
        expect(page.locator("#kahaf-panel")).to_be_visible(timeout=60000)
        assert ssl.get_server_certificate((ip, 8443), timeout=10) != before
        seen = opens()
        assert seen == ["open"] * 2, seen
    steps.get_by_role("button", name="Turn off").last.click()
    dialog.get_by_role("button", name="Turn off").click()
    expect(link).to_have_count(0, timeout=60000)
    expect(page.locator("body.modal-overlay-active")).to_have_count(0)
    expect(page.locator("#kahaf-remote")).to_be_visible(timeout=60000)
    print("PASS own authority: one file on a device ends the warnings of both panels in Chrome, also after a renewal, and it can be turned off")


def outside(page, steps, chrome, root, ip):
    """The way through ZeroTier. A stand-in plays that package, see install-init."""
    dialog = page.locator("#modal_overlay .modal")
    steps.get_by_role("button", name="Set up").click()
    network = page.locator("#kahaf-remote-network")
    network.fill("8056c2e21c000001")
    dialog.get_by_role("button", name="Save and apply").click()
    expect(page.locator("#kahaf-remote-info")).to_contain_text("16 characters")
    network.fill("0123456789ABCDEF")
    dialog.get_by_role("button", name="Save and apply").click()
    connect = steps.get_by_role("button", name="Connect")
    expect(connect).to_be_visible(timeout=60000)
    page.wait_for_load_state("networkidle")
    expect(steps).not_to_contain_text("[object")
    connect.click()
    expect(page.locator("#kahaf-remote-node")).to_have_text("a1b2c3d4e5")
    # The owner approves, the address comes.
    steps.get_by_role("button", name="Create certificate").click(timeout=60000)
    expect(page.locator("#kahaf-remote")).to_have_attribute("href", "https://10.99.0.1:8443/", timeout=30000)
    expect(steps).not_to_contain_text("Not running yet", timeout=60000)
    expect(steps).not_to_contain_text("[object")
    expect(page.locator("#kahaf-panel")).to_be_visible(timeout=60000)
    luci_outside(page, steps, chrome, root)
    no_warnings(page, steps, ip)
    steps.get_by_role("button", name="Turn off").click()
    expect(steps.get_by_role("button", name="Set up")).to_be_visible(timeout=60000)
    expect(page.locator("#kahaf-panel")).to_be_visible(timeout=60000)
    print("PASS panel from outside in LuCI: wrong number refused, zone applied, connected, approved, certificate, running, turned off")


def drive_copies(page):
    """The section for copies in Google Drive, with the real LuCI, rpcd and upload."""
    part, dialog = page.locator("#kahaf-drive"), page.locator("#modal_overlay .modal")
    expect(part).to_contain_text("Off. With it", timeout=30000)
    part.get_by_role("button", name="Set up Google Drive").click()
    script = page.locator("#kahaf-drive-script")
    expect(script).to_have_value(re.compile("const KEY = '[0-9a-f]{64}'"))
    page.locator("#kahaf-drive-url").fill("https://script.google.com/macros/s/AKfycb_made-up-for-this-test/exec")
    for name in ("pass", "again"):
        page.locator("#kahaf-drive-" + name).fill("twelve letters or more")
    dialog.get_by_role("button", name="Save and send the first copy").click()
    # Google cannot be reached from this machine. The router says so and goes on.
    expect(part.get_by_role("button", name="Turn off")).to_be_visible(timeout=30000)
    part.get_by_role("button", name="Turn off").click()
    dialog.get_by_role("button", name="Turn off").click()
    expect(part.get_by_role("button", name="Set up Google Drive")).to_be_visible(timeout=30000)
    # Something else than a copy: uploaded, looked at, refused and gone.
    part.get_by_role("button", name="Restore from a backup file").click()
    with page.expect_file_chooser() as chooser:
        dialog.get_by_role("button", name="Browse").click()
    chooser.value.set_files({"name": "photo.kahafos", "mimeType": "application/octet-stream", "buffer": b"no copy" * 100})
    dialog.get_by_role("button", name="Upload").click()
    page.locator("#kahaf-restore-pass").fill("twelve letters or more")
    dialog.get_by_role("button", name="Check the file").click()
    expect(page.locator(".alert-message.warning").filter(has_text="not a backup file of Kahaf OS")).to_be_visible(timeout=30000)
    page.locator(".alert-message.warning").filter(has_text="not a backup file").get_by_role("button").click()
    print("PASS copies in Google Drive from LuCI: script with a key, saved, turned off, a wrong file refused after the upload")


def run(browser, chrome, ip, root, chosen):
    context = browser.new_context(viewport={"width": 390, "height": 844})
    page = context.new_page()
    try:
        walk(page, chrome, ip, root, chosen)
    except BaseException:
        # The names on the page, for the next attempt. Never a value or the code.
        print("LuCI at", page.url.split("?")[0], page.evaluate(
            "[...document.querySelectorAll('[id],.modal,.alert-message')].map(e => e.tagName + '#' + e.id + '.' + e.className).join(' ')"))
        raise
    context.close()


def walk(page, chrome, ip, root, chosen):
    base, panel = f"http://{ip}", f"https://{ip}:8443/"
    page.set_default_timeout(30000)
    refused(page, base)
    page.goto(base + "/cgi-bin/luci/admin/services/kahaf")
    page.locator('[name="luci_password"]').fill(root)
    page.locator('[name="luci_password"]').press("Enter")
    steps = page.locator("#kahaf-steps")
    expect(steps).to_contain_text("Choose the two networks below")
    expect(steps.get_by_role("button", name="Create certificate")).to_be_disabled()
    expect(steps.get_by_role("button", name="Set owner password")).to_be_disabled()
    customer_network(page, steps)
    # The internet side is up, but nobody can choose it by mistake.
    for name in ("address", "customer_address"):
        offered = field(page, name).locator("option").evaluate_all("all => all.map(one => one.value)")
        assert ip in offered and "192.168.0.81" not in offered, offered
    expect(field(page, "wan").locator('option[value="kwan"]')).to_have_count(1)
    print("PASS internet side is not offered as a network for the panel or customers")
    field(page, "address").select_option(ip)
    field(page, "customer_address").select_option("10.23.2.1")
    switch_on(page, "enabled")
    switch_on(page, "billing")
    page.locator(".cbi-page-actions .cbi-button-apply").click()
    # LuCI applies, asks the router again and reloads the page.
    expect(steps).to_contain_text(f"Panel at {ip}. Customers on eth1.", timeout=60000)
    create = steps.get_by_role("button", name="Create certificate")
    expect(create).to_be_enabled(timeout=60000)
    page.wait_for_load_state("networkidle")
    create.click()
    shown = page.locator("#kahaf-fingerprint")
    expect(shown).to_have_text(re.compile("^([0-9A-F]{2}:){31}[0-9A-F]{2}$"))
    fingerprint = shown.inner_text().replace(":", "").lower()
    steps.get_by_role("button", name="Set owner password").click()
    code = page.locator("#kahaf-code")
    expect(code).to_have_text(re.compile("^[0-9a-f]{32}$"))
    # What the owner does by eye: the same fingerprint in LuCI and at the panel.
    pem = ssl.get_server_certificate((ip, 8443), timeout=10)
    assert hashlib.sha256(ssl.PEM_cert_to_DER_cert(pem)).hexdigest() == fingerprint
    other = chrome(pem)
    fresh = other.new_page(viewport={"width": 390, "height": 844})
    fresh.set_default_timeout(30000)
    fresh.goto(panel)
    fresh.locator("#code").fill(code.inner_text())
    fresh.locator("#next").click()
    fresh.locator("#password").fill(chosen)
    fresh.locator("#confirm").fill(chosen)
    fresh.locator("#next").click()
    expect(fresh.locator("#heading")).to_have_text("The account is ready")
    expect(page.get_by_text("The password is saved")).to_be_visible(timeout=30000)
    page.get_by_role("button", name="Close").click()
    expect(page.locator("#kahaf-panel")).to_have_attribute("href", panel, timeout=60000)
    # From LuCI's own page to the panel, as its link does.
    fresh.goto(base + "/cgi-bin/luci")
    fresh.evaluate("address => location.assign(address)", panel)
    fresh.wait_for_url(panel)  # Until its script has loaded, as goto does.
    fresh.locator("#login #password").fill(chosen)
    fresh.get_by_role("button", name="Sign in").click()
    expect(fresh.locator("#message")).to_have_text("No customers yet.")
    other.close()
    assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
    drive_copies(page)
    outside(page, steps, chrome, root, ip)
    # The setup page sends the owner there when the panel does not start.
    page.goto(base + "/cgi-bin/luci/admin/status/logs")
    expect(page.locator("#maincontent")).to_contain_text("System Log")
    print("PASS first setup from LuCI: networks, certificate, one-time code, password and running panel")
