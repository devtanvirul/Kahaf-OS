"""The checks of live_panel.sh: measured speeds against sent ones, the
settings, many readers at once, and the panel in Chrome."""
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import base64
import datetime
import json
import os
import re
import signal
import socket
import sqlite3
import struct
import subprocess
import sys
import time


def number(b):
    return int.from_bytes(b, "big")


class Reader:
    """What the HTTPS service sends for a page: one request, one connection."""
    def __init__(self, g):
        self.g, self.path = g, str(g["runtime"] / "control.sock")
        self.ticket = b""

    def ask(self, code, body=b""):
        # The writer accepts only the account of the service.
        script = ("import socket,sys\ns=socket.socket(socket.AF_UNIX,socket.SOCK_SEQPACKET)\ns.settimeout(10)\n"
                  "s.connect(sys.argv[1])\ns.sendall(bytes.fromhex(sys.argv[2]))\nprint(s.recv(9000).hex())")
        r = subprocess.run([sys.executable, "-I", "-c", script, self.path, (bytes([1, code]) + self.ticket + body).hex()],
                           check=True, capture_output=True, text=True, timeout=15, **self.g["user"])
        return bytes.fromhex(r.stdout)

    def login(self):
        self.ticket = b""
        reply = self.ask(1, self.g["password"].encode())
        assert reply[0] == 0, reply
        self.ticket = reply[1:]

    def monitor(self, action, interval=0, history=0, flags=0):
        return self.ask(77, bytes([action]) + interval.to_bytes(2, "big") + history.to_bytes(2, "big") + bytes([flags]))

    def live(self):
        """All rows of the newest reading."""
        r = self.ask(76, bytes(6))
        head = dict(flags=r[1], interval=number(r[2:4]), mode=r[6], settling=r[7], link=r[8], wan=number(r[9:13]),
                    wan_span=number(r[17:21]), down=number(r[21:27]), up=number(r[27:33]), serial=number(r[33:37]),
                    age=number(r[37:41]), span=number(r[41:45]), counted=number(r[45:47]), rows={})
        while True:
            assert len(r) == 1611, r[:8]
            at = 52
            while at < 1611 and r[at]:
                kind, mac = r[at], r[at + 1:at + 7].hex(":")
                assert mac not in head["rows"]
                head["rows"][mac] = (kind, number(r[at + 7:at + 11]), *((number(r[at + 16:at + 21]), number(r[at + 11:at + 16])) if kind == 2 else (0, 0)))
                at += 21 if kind == 2 else 11
            position = r[47:49]
            if position == b"\0\0":
                return head
            r = self.ask(76, r[33:37] + position)


def measured(g, reader):
    """Every customer's speed is the one that was sent to and from them."""
    settle = time.monotonic() + 25
    while True:
        first = reader.live()
        if first["mode"] == 1 and first["link"] == 2 and not first["settling"] and first["span"] and all(r[0] != 3 for r in first["rows"].values()):
            break
        assert time.monotonic() < settle, first
        time.sleep(1)
    sums, span, serials, wan = {}, 0, set(), [0, 0, 0, set()]
    end = time.monotonic() + 24
    while time.monotonic() < end:
        now = reader.live()
        if now["wan"] not in wan[3]:
            wan[3].add(now["wan"])
            wan[0] += now["down"]; wan[1] += now["up"]; wan[2] += now["wan_span"]
        if now["serial"] not in serials:
            serials.add(now["serial"])
            span += now["span"]
            for mac, (_, owner, down, up) in now["rows"].items():
                one = sums.setdefault(mac, [owner, 0, 0])
                one[1] += down; one[2] += up
        time.sleep(1)
    assert 6 <= len(serials) <= 10 and len(sums) == first["counted"], (len(serials), len(sums))
    plan = {mac.lower(): (owner, down, up) for owner, (mac, down, up) in g["plan"].items()}
    worst = 0
    for mac, (owner, down, up) in sums.items():
        want = plan.get(mac, (owner, 0, 0))
        assert owner == want[0]
        for bytes_, rate in ((down, want[1]), (up, want[2])):
            got = bytes_ * 8 / span
            # Packets leave in bursts, so a slow line may be one packet off.
            assert abs(got - rate) <= max(rate * .05, 3), (mac, got, rate)
            worst = max(worst, abs(got - rate) / rate if rate else 0)
    total = [sum(v[i] for v in g["plan"].values()) for i in (1, 2)]
    for i in (0, 1):
        got = wan[i] * 8 / wan[2]
        # The interface counts 14 bytes of Ethernet header more per packet.
        assert total[i] * .97 < got < total[i] * 1.06, (got, total)
    print(f"PASS {len(sums)} devices for {span / 1000:.0f} s: each speed is what was sent, at most {worst * 100:.1f}% off, and so is the internet line")


def settings(g, reader):
    r = reader.monitor(1)
    assert r == bytes([0, 0, 3, 1, 44, 15, 1]), r
    for interval, history, flags in ((0, 300, 15), (301, 3600, 15), (3, 29, 15), (3, 3601, 15), (60, 60, 15), (60, 299, 15), (1, 1201, 15), (3, 300, 16)):
        assert reader.monitor(2, interval, history, flags) == b"\4", (interval, history)
    for interval, history, flags in ((1, 1200, 15), (2, 30, 7), (5, 60, 3), (10, 300, 1), (15, 600, 0), (30, 900, 15), (60, 900, 15), (7, 120, 15), (300, 3600, 15)):
        assert reader.monitor(2, interval, history, flags)[0] == 0
        want = interval.to_bytes(2, "big") + history.to_bytes(2, "big") + bytes([flags, 0])
        assert reader.monitor(1)[1:] == want
        assert reader.live()["interval"] == interval
    assert reader.monitor(3)[0] and reader.ask(77)[0] and reader.ask(76)[0]
    saved = [p for p in g["state"].iterdir() if "monitor" in p.name]
    assert len(saved) == 1 and saved[0].stat().st_mode & 0o777 == 0o600 and saved[0].stat().st_uid == g["uid"]
    print("PASS monitoring settings: every offered interval, own ones, refused combinations, one private file")
    return saved[0]


def cadence(g, reader):
    """More pages do not cause more readings, and nobody watching causes none."""
    sample = g["runtime"]
    for interval in (1, 5):
        assert reader.monitor(2, interval, 60, 15)[0] == 0
        reader.live()
        time.sleep(interval + 2.5)
        serials, wan, end = set(), set(), time.monotonic() + 10
        with ThreadPoolExecutor(4) as pool:
            while time.monotonic() < end:
                for one in pool.map(lambda _: reader.live(), range(4)):
                    serials.add(one["serial"]); wan.add(one["wan"])
                time.sleep(.3)
        most = 10 // interval + 2
        assert most - 4 <= len(serials) <= most and len(wan) <= most, (interval, len(serials), len(wan))
    files = lambda: {p.name: p.stat().st_mtime_ns for p in sample.iterdir() if p.name.startswith("live")}
    time.sleep(22)
    quiet = files()
    time.sleep(6)
    assert files() == quiet, "the collector still reads without a watcher"
    before = accounted(g)
    assert reader.monitor(2, 3, 300, 0)[0] == 0
    off = reader.live()
    assert not off["flags"] & 1 and not off["rows"] and not off["down"]
    time.sleep(9)
    assert accounted(g) > before
    assert reader.monitor(2, 3, 300, 15)[1:] == bytes([0, 3, 1, 44, 15, 1])
    print("PASS four pages at 1 and 5 seconds share one reading, no reading without a page, accounting goes on while speeds are off")


def accounted(g):
    with sqlite3.connect(f"file:{g['state'] / 'usage.db'}?mode=ro", uri=True, timeout=10) as conn:
        return conn.execute("SELECT sum(up+down) FROM usage_daily WHERE day=?", (g["day"](0),)).fetchone()[0]


def restarted(g, reader, saved):
    """A new writer, as after a reboot or an upgrade, keeps the settings. A damaged file means the defaults."""
    assert reader.monitor(2, 5, 600, 13)[0] == 0
    writer = lambda: next(p for p in g["processes"] if p.poll() is None and str(p.args[0]).endswith("/billing"))
    for damage, want in ((None, bytes([0, 5, 2, 88, 13, 0])), (b"\xff" * 40, bytes([0, 3, 1, 44, 15, 1]))):
        old = writer()
        old.send_signal(signal.SIGTERM)
        old.wait(10)
        if damage:
            saved.write_bytes(damage)
        g["background"](g["build"] / "billing", "service", g["state"], g["runtime"], "management", "customer", "-", **g["user"])
        g["until"](lambda: answers(reader), "the writer after a restart")
        assert reader.monitor(1)[1:] == want
    assert reader.monitor(2, 3, 300, 15)[0] == 0
    print("PASS settings after a restart, defaults for a damaged file")


def answers(reader):
    try:
        reader.login()
        return True
    except (subprocess.CalledProcessError, AssertionError):
        return False


SHOTS = os.environ.get("SHOTS")  # A folder for pictures of the payment pages.
BENGALI = re.compile("[\u0980-\u09f1\u09f4-\u09ff]")  # Without the sign of the taka.


# A payment QR with invented data: TANVIR ISLAM, no amount.
QR = ("iVBORw0KGgoAAAANSUhEUgAAALQAAAC0AQAAAAAVtjufAAABe0lEQVR4nO2XMW7kMBAEi4vNmz/Y/z9LP2i+oC7Q4iLDBhYDOLEicoICVWyOqCVfPefxZRn+"
      "6rP1JywIXLDLqyxIx/hoNCK0Jve0g+tnhe0ir2txT0f9AFzHfRFX92ecH/g557AD+ZDzg/+gWuiw/+U7P/+fA+nY+X2CABvgyr7yGec7PxGl0EJqBv2gaA0m"
      "mnbWP2qSBmlDKh1eP9YGYqlxmG+KISkJTYb5bYq1VbGto/woxdhCWzLLp5YGKpZx/4kxpCUBGM5/eEt/nzSH/aiBW1H0Duokvxa81Uvr8P4C0jYQqpPrf0KB"
      "xesKuMKGDvdPUku5T/B0/2lS05rapg77b6VNoe/wDOezsTSJlvsFxvgPWFwb4Vxn72xYe3R/TUrt3arvwWj+I0WhBMhw/1ElofdAhr+/QGiakpgw7Ceagigm"
      "jva3B7A2SU/PYvWsfMr5tr5fJHEF7Dh/1Yt9zhan8x9NNTa9r3Dj/T9pivddd/T+s/7+r3+1/g8hm5J6JNFX4QAAAABJRU5ErkJggg==")


def shut(page):
    """The sheet of a customer lies over the page: it is closed first."""
    sheet = page.locator(".sheet:not([hidden])")
    if sheet.count():
        sheet.locator(".sheet-close").click()
        assert not sheet.count()


def unfold(page, number):
    """The line of one customer in the list, with its sheet open."""
    shut(page)
    card = page.locator("article.customer").filter(has_text=number)
    card.locator(".open").click()
    card.locator(".sheet").wait_for()
    return card


def wording(page, expect, state, nav):
    """Every text of the customer pages can be changed, and the WhatsApp button leads where the owner says."""
    nav("Portal texts")
    view = page.locator("#words")
    panel, paper, info = view.locator(".words"), view.locator(".portal-page"), view.locator(".words > [role=status]")
    pill = lambda name: view.get_by_role("group", name="Page", exact=True).get_by_role("button", name=name, exact=True).click()
    save = lambda: panel.get_by_role("button", name="Save", exact=True).click()
    expect(paper.locator("h3")).to_be_visible()
    save()
    expect(info).to_have_text("Nothing was changed.")
    # Each place opens its fields, and every field has its own page beside it.
    wide = "document.documentElement.scrollWidth - innerWidth"
    for name in ("Bill due", "Expired", "Internet on", "Money sent", "New device", "Blocked", "Pay next month", "All buttons", "WhatsApp", "Messages", "Name & phone"):
        pill(name)
        expect(paper).to_be_visible()
        assert panel.locator(".word").count() and page.evaluate(wide) <= 0, name
    pill("Bill due")
    body = panel.get_by_label("Message", exact=True)
    original = body.input_value()
    body.fill("Bill {typo}")
    save()
    expect(info).to_contain_text("Unknown placeholder")
    body.fill(original)
    pill("Internet on")
    expect(panel).to_contain_text("Shared by Bill due and Internet on")
    panel.get_by_label("Title", exact=True).fill("নেট <b>চালু</b>")
    expect(paper.locator("h3")).to_have_text("নেট <b>চালু</b>")
    expect(paper.locator("h3")).to_have_class(re.compile("lit"))
    panel.get_by_role("switch", name="Show: Message").click()
    expect(paper.locator("h3 + p")).to_have_count(0)
    panel.get_by_label("Under the number of days").fill("")
    pill("Bill due")
    save()
    expect(info).to_have_text('Write a text for "Under the number of days".')
    expect(panel.get_by_label("Under the number of days")).to_be_focused()
    assert not (state / "words").exists()
    panel.get_by_label("Under the number of days").fill("দিন")
    pill("Bill due")
    expect(panel.get_by_label("Title", exact=True)).not_to_have_value("")
    pill("WhatsApp")
    to = panel.get_by_label("WhatsApp number or link")
    to.fill("not a number")
    save()
    expect(info).to_contain_text("WhatsApp: write a number")
    to.fill("wa.me/8801812345678")
    for name in ("Bill due", "Expired", "Money sent", "New device", "Blocked"):
        panel.get_by_label(name, exact=True).set_checked(False)
    panel.get_by_label("Internet on", exact=True).set_checked(True)
    panel.get_by_label("Button to WhatsApp").fill("আমাকে লিখুন")
    pill("Name & phone")
    panel.get_by_label("Network name").fill("আলোর নেট")
    expect(paper.locator(".preview-head > b")).to_have_text("আলোর নেট")
    save()
    expect(info).to_have_text("Saved. Customers see it at once.")
    stored = (state / "words").read_bytes()
    assert (state / "words").stat().st_mode & 0o777 == 0o600 and stored.startswith(b"KPW\1")
    assert "আমাকে লিখুন".encode() in stored and b"https://wa.me/8801812345678" in stored and stored.endswith(b"\x72\0\1o")
    if SHOTS:
        view.screenshot(path=f"{SHOTS}/words.png")
    # Read again, and drawn by the router for a real customer too.
    nav("Overview")
    nav("Portal texts")
    pill("Internet on")
    expect(panel.get_by_label("Title", exact=True)).to_have_value("নেট <b>চালু</b>")
    expect(panel.get_by_role("switch", name="Show: Message")).not_to_be_checked()
    expect(paper.locator(".preview-link")).to_have_text("আমাকে লিখুন")
    nav("Portal preview")
    page.locator("#portal .tabs").get_by_role("button", name="Active").click()
    drawn = page.locator("#portal .portal-page")
    expect(drawn.locator("h3")).to_have_text("নেট <b>চালু</b>")
    expect(drawn.locator(".trip .ring")).to_be_visible()
    # The standard texts are a press away.
    nav("Portal texts")
    pill("Internet on")
    panel.get_by_role("button", name="Standard texts").click()
    expect(panel.get_by_label("Title", exact=True)).to_have_value("ইন্টারনেট চালু আছে")
    save()
    expect(info).to_have_text("Saved. Customers see it at once.")
    assert "নেট <b>".encode() not in (state / "words").read_bytes()
    print("PASS portal texts: every place, live sample, hidden text, refused ones, WhatsApp link and pages, standard texts", flush=True)


def modules(path):
    """The dark modules of a QR, whether its lines start absolute or relative."""
    dark, x, y = set(), 0, 0.0
    for step, a, b in re.findall(r"([MmhH])(-?[\d.]+)(?: (-?[\d.]+))?", path):
        if step == "h":
            dark.update((x + i, int(y)) for i in range(int(a)))
            x += int(a)
        else:
            x, y = (int(a), float(b)) if step == "M" else (x + int(a), y + float(b))
    return dark


def payments(page, expect, state, nav):
    """The owner stores a payment QR, sees it in the previews and settles what customers say."""
    records = lambda text: sqlite3.connect(f"file:{state}/billing.db?mode=ro", uri=True).execute(text).fetchall()
    newest = lambda owner: records(f"SELECT rev,until_day,credit,months,amount,fee FROM ledger WHERE id={owner} ORDER BY rev DESC LIMIT 1")[0]
    dhaka = datetime.timezone(datetime.timedelta(hours=6))
    now = datetime.datetime.now(dhaka)
    today = int(now.strftime("%Y%m%d"))

    def tell(*rows):
        """The file that the portal writes, see policy/claims.c. Version 1 is that of 0.65.0, without method and transaction ID."""
        version = 2 if any(len(row) > 5 for row in rows) else 1
        data = b"KPC" + bytes([version])
        for owner, amount, name, last, refusals, *sent in sorted(rows):
            data += b"".join(n.to_bytes(8, "big") for n in (owner, newest(owner)[0], amount, int(now.timestamp()))) + today.to_bytes(4, "big")
            data += bytes([1, refusals]) + (today if refusals else 0).to_bytes(4, "big") + name.encode().ljust(120, b"\0") + last.encode()
            if version == 2:
                data += bytes([sent[0]]) + sent[1].encode().ljust(24, b"\0")
        draft = state / "payclaims.draft"
        draft.write_bytes(data)
        draft.chmod(0o600)
        draft.rename(state / "payclaims")

    nav("Bangla QR")
    view = page.locator("#payqr")
    code, opened = view.locator(".panel").nth(0), view.locator(".panel").nth(1)
    info = code.get_by_role("status")
    expect(code.locator(".qr-picture")).to_have_text("No QR yet")
    code.get_by_role("switch").click()
    expect(info).to_have_text("Choose the QR image first.")
    expect(code.get_by_role("switch")).not_to_be_checked()
    image = code.get_by_label("QR image", exact=True)
    image.set_input_files({"name": "note.png", "mimeType": "image/png", "buffer": b"no picture"})
    expect(info).to_have_text("This is no PNG or JPG picture.")
    image.set_input_files({"name": "empty.png", "mimeType": "image/png", "buffer": page.locator("header").first.screenshot()})
    expect(info).to_have_text("No QR code was found. Use a sharp picture that shows the whole code.")
    image.set_input_files({"name": "qr.png", "mimeType": "image/png", "buffer": base64.b64decode(QR)})
    expect(info).to_have_text("Bangla QR read: TANVIR ISLAM. Press Save.")
    expect(code.get_by_label("Name shown under the QR")).to_have_value("TANVIR ISLAM")
    expect(code.get_by_role("switch")).to_be_checked()
    code.get_by_label("Name shown under the QR").fill("")
    code.get_by_role("button", name="Save").click()
    expect(info).to_contain_text("Write the name of the QR account.")
    code.get_by_label("Name shown under the QR").fill("Tanvir <Net>")
    code.get_by_role("button", name="Save").click()
    expect(info).to_have_text("Saved. Customers see it at once.")
    assert (state / "payqr").stat().st_mode & 0o777 == 0o600

    expect(opened.get_by_role("switch", name="bKash")).to_be_disabled()
    opened.get_by_role("switch", name="Open after expiry").click()
    opened.get_by_role("switch", name="Nagad").click()
    opened.get_by_label("Speed for each device").select_option("256 kbps")
    more = opened.get_by_label("Extra addresses")
    for wrong in ("10.0.0.1", "bank", "bank..example", "-a.example", "b_c.example"):
        more.fill(wrong)
        opened.get_by_role("button", name="Save").click()
        expect(opened.get_by_role("status")).to_contain_text(f'"{wrong}" is no website name')
    more.fill("https://Bank.example.com/app, api.bank.example.com\nbank.example.com")
    opened.get_by_role("button", name="Save").click()
    expect(opened.get_by_role("status")).to_have_text("Saved. It works within a minute, while Access by plan is on.")
    expect(more).to_have_value("bank.example.com\napi.bank.example.com")
    nav("Overview")
    nav("Bangla QR")
    expect(more).to_have_value("bank.example.com\napi.bank.example.com")
    expect(opened.get_by_role("switch", name="Nagad")).not_to_be_checked()
    expect(opened.get_by_role("switch", name="WhatsApp")).to_be_checked()
    expect(opened.get_by_label("Speed for each device")).to_have_value("256")
    expect(code.get_by_label("Name shown under the QR")).to_have_value("Tanvir <Net>")
    drawn = code.locator("svg.qr path").get_attribute("d")
    if SHOTS:
        view.screenshot(path=f"{SHOTS}/payqr.png")

    # The samples, then the page of the router for an expired customer.
    code.get_by_role("button", name="Preview").click()
    paper = page.locator("#portal .portal-page")
    expect(paper.locator("svg.qr path")).to_be_attached()
    assert len(modules(drawn)) > 200 and modules(paper.locator("svg.qr path").get_attribute("d")) == modules(drawn)
    expect(paper).to_contain_text("৳617 লিখে টাকা পাঠান")
    expect(paper).to_contain_text("Tanvir <Net>")
    # Which sites stay open without a plan is not told, by wish of the owner (2027-01-02).
    expect(paper.locator(".open")).to_have_count(0)
    expect(paper).not_to_contain_text("WhatsApp লেখা")
    assert "Kahaf" not in paper.inner_text()
    if SHOTS:
        paper.screenshot(path=f"{SHOTS}/sample.png")
    page.locator("#portal .tabs").get_by_role("button", name="Grace").click()
    expect(paper).to_contain_text("QR দিয়ে বিল দিন")
    expect(paper.locator("svg.qr")).to_have_count(0)
    nav("Overview")
    due = page.locator("#overview .due").filter(has_text="KH-009")
    due.get_by_role("button", name="Portal of").click()
    paper = page.locator("#portalPreview .portal-page")
    expect(paper.locator("svg.qr path")).to_be_attached()
    assert modules(paper.locator("svg.qr path").get_attribute("d")) == modules(drawn)
    expect(paper.locator("ol li")).to_have_count(3)
    if SHOTS:
        paper.screenshot(path=f"{SHOTS}/real.png")
    page.locator("#portalPreview").get_by_role("button", name="Close").click()

    # Nobody waits, then seven: more than one answer of the router holds.
    box = page.locator(".claims")
    expect(box).to_be_hidden()
    fees = {owner: fee for owner, fee in records("SELECT id,fee FROM ledger l WHERE rev=(SELECT max(rev) FROM ledger WHERE id=l.id)")}
    tell((9, fees[9], "রহিম <b>", "4821", 0), (25, fees[25] - 100, "করিম", "9035", 2), *((n, 100, "X", "0000", 0) for n in (26, 27, 41, 42, 57)))
    page.get_by_role("button", name="Refresh").first.click()
    expect(box).to_be_visible()
    expect(box.locator(".chip").first).to_have_text("7 waiting")
    whole, short = (box.locator(".claim").filter(has_text=f"KH-{n:03}") for n in (9, 25))
    expect(whole.locator("dd")).to_have_text([re.compile(r"^\d+:\d\d [AP]M$"), f"৳{fees[9]}", f"৳{fees[9]}", "রহিম <b>", "•••• 4821"])
    expect(whole.locator(".chip")).to_have_text("Waiting")
    expect(short.locator(".chip")).to_have_text("৳100 short")
    expect(short).to_contain_text("Not found today2 times")
    if SHOTS:
        box.screenshot(path=f"{SHOTS}/claims.png")
        page.set_viewport_size({"width": 390, "height": 900})
        box.screenshot(path=f"{SHOTS}/claims-phone.png")
    for width in (320, 1440):
        page.set_viewport_size({"width": width, "height": 1000})
        assert page.evaluate("document.documentElement.scrollWidth <= innerWidth"), width
    before = newest(9)
    whole.get_by_role("button", name="Received, turn on").click()
    expect(page.locator("#message")).to_contain_text(f"৳{fees[9]} · Paid through")
    expect(box.locator(".claim")).to_have_count(6)
    after = newest(9)
    assert after[0] == before[0] + 1 and after[1] > today and after[2:5] == (0, 1, fees[9]), after
    assert records(f"SELECT method,reference FROM payment_note WHERE id=9 AND rev={after[0]}") == [(5, "Bangla QR 4821")]
    before = newest(25)
    short.get_by_role("button", name=f"Received ৳{fees[25] - 100}").click()
    expect(page.locator("#message")).to_contain_text(f"Credit ৳{fees[25] - 100}")
    after = newest(25)
    assert after[1] == before[1] and after[2:5] == (fees[25] - 100, 0, fees[25] - 100), after
    lost = box.locator(".claim").filter(has_text="KH-041")
    before = newest(41)
    lost.get_by_role("button", name="Not found").click()
    expect(page.locator("#message")).to_contain_text("now sees that the money was not found.")
    expect(box.locator(".claim")).to_have_count(4)
    assert newest(41) == before
    # Settled somewhere else in the meantime: nothing is booked.
    before = newest(57)
    tell((57, 100, "X", "0000", 0, 2, "9AB7XYZ123"))
    data = bytearray((state / "payclaims").read_bytes())
    page.get_by_role("button", name="Refresh").first.click()
    expect(box.locator(".claim")).to_have_count(1)
    expect(box.locator("dd").nth(4)).to_have_text("bKash · •••• 0000")
    expect(box.locator("dd").nth(5)).to_have_text("9AB7XYZ123")
    expect(box.locator(".repeated")).to_have_count(0)
    page.route("**/api/review", lambda route: route.fulfill(status=404, json={"error": "changed"}))
    box.get_by_role("button", name="Received ৳100").click()
    expect(page.locator("#message")).to_contain_text("Not saved. The account changed")
    page.unroute("**/api/review")
    assert newest(57) == before and (state / "payclaims").read_bytes() == data
    tell()
    page.get_by_role("button", name="Refresh").first.click()
    expect(box).to_be_hidden()
    next_month(page, expect, nav, tell, newest, records, now.date())
    collected(page, expect, nav, newest, records, now.date())
    office(page, expect, nav, tell, newest, records, now.date())

    nav("Bangla QR")
    code.get_by_role("button", name="Remove").click()
    expect(info).to_have_text("Press Save to remove the QR from the portal.")
    code.get_by_role("button", name="Save").click()
    expect(info).to_have_text("Saved. The portal shows no QR.")
    expect(more).to_have_value("bank.example.com\napi.bank.example.com")  # The other card is as it was.
    print("PASS payment QR in the panel: picture read, saved, shown in the previews, payments confirmed, short, refused and refused by the router", flush=True)


def next_month(page, expect, nav, tell, newest, records, today):
    """KH-010 pays 600 a month and is a few days late. The owner lets this customer pay next month."""
    show = lambda day: day.strftime("%d/%m/%Y")
    number = lambda day: int(day.strftime("%Y%m%d"))
    after = lambda days: today + datetime.timedelta(days=days)
    grace = lambda: records("SELECT grace FROM ledger WHERE id=10 ORDER BY rev DESC LIMIT 1")[0][0]
    message, box = page.locator("#message"), page.get_by_role("dialog", name="Pay next month")
    due = page.locator("#overview .due").filter(has_text="KH-010")
    sums, info = box.locator(".sums dd"), box.get_by_role("status")
    day, yes = box.get_by_label("Last day with internet"), box.get_by_role("button", name="Confirm")
    shoot = lambda what, name: SHOTS and what.screenshot(path=f"{SHOTS}/{name}.png")
    nav("Overview")
    shoot(due, "later-grace")
    due.get_by_role("button", name="Pay next month").click()
    # Day 5 of the next month comes first.
    expect(day).to_have_value(str((today.replace(day=1) + datetime.timedelta(days=31)).replace(day=5)))
    day.fill(str(after(3)))
    expect(sums).to_have_count(2)
    expect(sums.first).to_have_text("৳600")
    expect(sums.last).to_have_text("৳0")
    expect(day).to_have_js_property("min", str(today))
    day.fill(str(after(400)))
    expect(info).to_contain_text("Choose a day from today to")
    expect(yes).to_be_disabled()
    day.fill(str(after(38)))
    expect(sums).to_have_text(["৳600", "৳1,200", "৳0"])
    shoot(box, "later-dialog")
    page.set_viewport_size({"width": 320, "height": 800})
    assert page.evaluate("document.documentElement.scrollWidth <= innerWidth && document.querySelector('dialog').scrollWidth <= document.querySelector('dialog').clientWidth")
    page.set_viewport_size({"width": 1440, "height": 1000})
    # Two days in a row at once: only the last one can be confirmed.
    page.route("**/api/customer-confirm", lambda route: route.fulfill(status=404, json={"error": "gone"}))
    yes.click()
    expect(info).to_contain_text("Nothing was saved.")
    page.unroute("**/api/customer-confirm")
    day.fill(str(after(37)))
    day.fill(str(after(38)))
    expect(sums).to_have_count(3)
    before = newest(10)
    yes.click()
    expect(message).to_have_text(f"KH-010 · Internet until {show(after(38))}.")
    assert newest(10)[:3] == (before[0] + 1, before[1], before[2]) and grace() // 10000 == 6 + 2, grace()
    expect(due.locator(".chip")).to_have_text("1 month due")
    expect(due.locator(".due-line")).to_have_text("Turns off after" + show(after(38)))
    due.get_by_role("button", name="Portal of").click()
    paper = page.locator("#portalPreview .portal-page")
    expect(paper).to_contain_text("আপনার ১ মাসের বিল বাকি")
    page.locator("#portalPreview").get_by_role("button", name="Close").click()
    # Back to the usual grace days.
    due.get_by_role("button", name="Change date").click()
    expect(info).to_have_text("This is the day that is set now.")
    box.get_by_role("button", name="Back to the usual grace days").click()
    expect(sums).to_have_count(2)
    yes.click()
    expect(message).to_contain_text("Back to the usual grace days.")
    assert grace() == 6
    # Forty days unpaid: the second month has begun.
    nav("Customers")
    page.locator("#find").fill("KH-010")
    card = unfold(page, "KH-010")
    expect(card.locator(".later-strip")).to_contain_text("Not agreed")
    card.get_by_role("button", name="Manage").click()
    card.get_by_role("button", name="Plan and access").click()
    plan = page.get_by_role("dialog", name="Customer details")
    plan.get_by_label("Paid through").fill(str(after(-40)))
    plan.get_by_label("Grace days").fill("-1")
    plan.get_by_role("button", name="Review details").click()
    plan.get_by_role("button", name="Confirm").click()
    expect(message).to_contain_text("Saved")
    card.locator(".later-strip").get_by_role("button", name="Choose a day").click()
    expect(sums.first).to_have_text("৳1,200")
    day.fill(str(after(5)))
    expect(sums).to_have_text(["৳1,200", "৳0"])
    yes.click()
    expect(message).to_contain_text("Internet until")
    expect(card.locator(".later-strip strong")).to_have_text(f"2 months due · off after {show(after(5))}")
    shoot(card, "later-card")
    nav("Billing")
    row = page.get_by_role("region", name="Paying next month")
    expect(row).to_contain_text("1 customer")
    expect(row.locator(".chip")).to_have_text("৳1,200")
    expect(row.locator(".later-list button")).to_contain_text("2 months")
    shoot(row, "later-list")
    page.get_by_role("button", name="Collection list", exact=True).click()
    desk = page.get_by_role("region", name="Collection list", exact=True)
    expect(desk.locator(".dues-row").first).to_be_visible(timeout=25000)
    desk.get_by_label("Collection filter").select_option("Pay next month")
    expect(desk.locator(".dues-row")).to_have_count(1)
    expect(desk.locator(".dues-row")).to_contain_text("৳1,200 due")
    # The payment form: all of it, or the oldest month.
    nav("Overview")
    expect(due.locator(".sums dd")).to_have_text(["৳600", "৳600", "৳1,200"])
    expect(due.locator(".sums dt").first).to_have_text(re.compile("^" + show(after(-39))))
    shoot(due, "later-due")
    due.get_by_role("button", name="Pay bill of").click()
    page.get_by_role("dialog", name="Collect bill").get_by_role("button", name="Other ways to record a payment").click()
    quote = page.locator(".quote").filter(has_text="2 months due")
    amount, note = quote.get_by_label("Amount", exact=True), quote.get_by_role("status")
    expect(amount).to_have_value("1200")
    expect(quote.get_by_label("Calculate expiry")).to_be_hidden()
    quote.get_by_role("button", name="Review payment").click()
    expect(note.locator("dd")).to_have_text(["2", "৳0", re.compile(r"^\d\d/\d\d/\d{4}$")])
    shoot(quote, "later-pay")
    note.get_by_role("button", name="Back").click()
    quote.get_by_role("button", name="4 months", exact=True).click()
    expect(amount).to_have_value("2400")
    quote.get_by_role("button", name="1 month", exact=True).click()
    expect(amount).to_have_value("600")
    quote.get_by_role("button", name="Review payment").click()
    expect(note.locator("dd")).to_have_text(["1, the oldest", "৳600", show(after(5))])
    shoot(quote, "later-part")
    # The same part as a payment that the customer reports.
    nav("Overview")
    tell((10, 600, "রহিম", "4821", 0))
    page.get_by_role("button", name="Refresh").first.click()
    claim = page.locator(".claims .claim").filter(has_text="KH-010")
    expect(claim.locator(".chip")).to_have_text("৳600 short")
    before = newest(10)
    claim.get_by_role("button", name="Received ৳600").click()
    expect(message).to_contain_text("1 month cleared · Credit ৳0")
    assert newest(10)[3:5] == (1, 600) and newest(10)[1] < number(today) and grace() > 10000
    tell()
    expect(due.locator(".chip")).to_have_text("1 month due")
    # Off now, and on again for another week.
    due.get_by_role("button", name="Turn off now").click()
    stop = page.get_by_role("dialog", name="Turn off now")
    expect(stop.locator(".sums dd")).to_have_text(["৳600"])
    shoot(stop, "later-stop")
    stop.get_by_role("button", name="Confirm").click()
    expect(message).to_have_text("KH-010 · The internet is off.")
    expect(due.locator(".due-line")).to_have_text("Turned off after" + show(after(-1)))
    expect(due.get_by_role("button", name="Turn off now")).to_be_disabled()
    due.get_by_role("button", name="Change date").click()
    day.fill(str(after(7)))
    expect(yes).to_be_enabled()
    yes.click()
    expect(due.locator(".due-line")).to_have_text("Turns off after" + show(after(7)))
    # All paid: the usual grace days hold again.
    due.get_by_role("button", name="Pay bill of").click()
    collect = page.get_by_role("dialog", name="Collect bill")
    collect.get_by_label("Amount received").fill("600")
    collect.get_by_role("button", name="Collect ৳600").click()
    expect(message).to_contain_text("৳600 collected · Paid up to")
    expect(card).to_contain_text("Active")
    assert newest(10)[1] >= number(today) and grace() == -1
    page.locator("#find").fill("")
    nav("Billing")
    expect(row).to_be_hidden()
    print("PASS pay next month: day, refusal, back, two months, list, part of the bill, off now, on again and paid", flush=True)


def collected(page, expect, nav, newest, records, today):
    """KH-026 pays 150 a month and has not paid for four. Any amount clears the oldest months, and the rest stays due."""
    show = lambda day: day.strftime("%d/%m/%Y")
    message, box = page.locator("#message"), page.get_by_role("dialog", name="Collect bill")
    row = lambda: records("SELECT until_day,credit,grace,op,amount FROM ledger WHERE id=26 ORDER BY rev DESC LIMIT 1")[0]
    nav("Customers")
    page.locator("#find").fill("KH-026")
    card = unfold(page, "KH-026")
    card.get_by_role("button", name="Manage").click()
    card.get_by_role("button", name="Plan and access").click()
    plan = page.get_by_role("dialog", name="Customer details")
    plan.get_by_label("Monthly fee").fill("150")
    plan.get_by_label("Paid through").fill(str(today - datetime.timedelta(days=100)))
    plan.get_by_label("Grace days").fill("5")
    plan.get_by_role("button", name="Review details").click()
    plan.get_by_role("button", name="Confirm").click()
    expect(message).to_contain_text("Saved")
    # The agreement alone: the months off stay due unless the owner says so.
    card.locator(".later-strip").get_by_role("button", name="Choose a day").click()
    later = page.get_by_role("dialog", name="Pay next month")
    expect(later.locator(".sums dt").first).to_have_text("Due now · 4 months")
    expect(later.locator(".sums dd").first).to_have_text("৳600")
    later.get_by_label("Do not charge the days without internet").check()
    expect(later.locator(".sums dd").first).to_have_text("৳150")
    later.get_by_role("button", name="Cancel").click()

    pay, amount, result = card.locator(".daily .pay"), box.get_by_label("Amount received"), box.locator(".sums").last
    pay.click()
    expect(box.locator(".collect-total")).to_have_text("4 months due · ৳600")
    expect(box.locator(".day-options button")).to_have_text(["1 month৳150", "2 months৳300", "3 months৳450", "All 4 months৳600"])
    amount.fill("no")
    expect(box.get_by_role("status")).to_contain_text("Enter whole taka")
    amount.fill("350")
    expect(result.locator("dt")).to_have_text(["Paid up to · 2 months 10 days", "Still due · 2 months"])
    expect(result.locator("dd").nth(1)).to_have_text("৳250")
    day = box.get_by_label("Internet stays on until")
    fifth = today.replace(day=5) if today.day <= 5 else (today.replace(day=1) + datetime.timedelta(days=31)).replace(day=5)
    expect(day).to_have_value(str(fifth))
    paid = result.locator("dd").first.inner_text()
    if SHOTS:
        box.screenshot(path=f"{SHOTS}/collect.png")
    page.set_viewport_size({"width": 320, "height": 800})
    assert page.evaluate("document.querySelector('dialog').scrollWidth <= document.querySelector('dialog').clientWidth")
    page.set_viewport_size({"width": 1440, "height": 1000})
    until, before = today + datetime.timedelta(days=6), newest(26)
    day.fill(str(until))
    # The day is saved, the payment is refused: said so, and nothing was collected.
    page.route("**/api/review", lambda route: route.fulfill(status=404, json={"error": "gone"}))
    box.get_by_role("button", name="Collect ৳350").click()
    expect(box.get_by_role("status")).to_contain_text("The payment was not saved. Only the last day with internet was.")
    page.unroute("**/api/review")
    assert newest(26)[:3] == (before[0] + 1, before[1], before[2])
    box.get_by_role("button", name="Cancel").click()
    pay.click()
    amount.fill("350")
    expect(day).to_have_value(str(until))
    box.get_by_role("button", name="Collect ৳350").click()
    expect(message).to_have_text(f"KH-026 · ৳350 collected · Paid up to {paid} · ৳250 still due · Internet until {show(until)}.")
    after = newest(26)
    ended = datetime.date(after[1] // 10000, after[1] // 100 % 100, after[1] % 100)
    assert paid == show(ended + datetime.timedelta(days=10)), (paid, ended)
    assert after[0] == before[0] + 2 and after[2:5] == (50, 2, 350) and before[1] < after[1] < int(today.strftime("%Y%m%d")), after
    assert row()[3:] == (1, 350)  # The payment is the newest entry, so it can be reversed.
    expect(card.locator(".later-strip strong")).to_have_text(f"2 months due · paid up to {paid} · off after {show(until)}")
    card.get_by_role("button", name="Portal", exact=True).click()
    paper = page.locator("#portalPreview .portal-page")
    expect(paper).to_contain_text("আপনার ২ মাসের বিল বাকি")
    expect(paper).to_contain_text("৳250")
    page.locator("#portalPreview").get_by_role("button", name="Close").click()
    # Less than a month: it only makes the next one cheaper.
    pay.click()
    amount.fill("40")
    expect(result.locator("dd").first).to_have_text(re.compile(r"^\d\d/\d\d/\d{4}$"))
    box.get_by_role("button", name="Collect ৳40").click()
    expect(message).to_contain_text(" · ৳210 still due")
    pay.click()
    box.get_by_role("button", name="All 2 months").click()
    expect(result.locator("dd").last).to_have_text("৳0")
    box.get_by_role("button", name="Collect ৳210").click()
    expect(card).to_contain_text("Active")
    assert row()[1:3] == (0, 5) and newest(26)[1] >= int(today.strftime("%Y%m%d"))
    page.locator("#find").fill("")
    print("PASS collect: 350 of 600 clears two months and leaves 250, refusal, less than a month, all of it", flush=True)


def office(page, expect, nav, tell, newest, records, today):
    """The month in numbers, tabs of a customer, corrected receipts, groups, several customers at once, a part payment and names of devices."""
    message, desk = page.locator("#message"), page.locator("#overview .desk")
    dialog = lambda name: page.locator("dialog[open]").filter(has=page.get_by_role("heading", name=name))
    taka = lambda value: f"৳{value:,}"

    def tab(card, name):
        card.locator(".folio-tabs").get_by_role("button", name=name, exact=True).click()

    # Every number of the summary is what the records say.
    month = today.strftime("%Y%m")
    paid = records(f"SELECT sum(amount) FROM ledger l WHERE op IN (1,2) AND day/100={month} AND NOT EXISTS "
                   "(SELECT 1 FROM ledger n WHERE n.id=l.id AND n.rev=l.rev+1 AND n.op IN (2,3))")[0][0] or 0
    nav("Billing")
    business = page.get_by_role("region", name="Billing summary")
    tiles = business.locator(".business-tiles b")
    expect(tiles).to_have_count(8)
    expect(tiles.first).to_have_text(taka(paid))
    owed = tiles.nth(4).inner_text()
    business.get_by_role("button", name="Outstanding").first.click()
    listing = page.get_by_role("region", name="Collection list", exact=True)
    expect(listing.locator(".collection-stats b").first).to_have_text(owed)
    expect(listing.get_by_label("Collection filter")).to_have_value("Unpaid")

    # A tab for each part. Notes come back as they were written.
    nav("Customers")
    page.locator("#find").fill("KH-003")
    card = unfold(page, "KH-003")
    tab(card, "Notes")
    note = "উপরের তলা\n" + "second line " * 14
    card.get_by_label("Group", exact=True).fill("AP one")
    card.get_by_label("Connection").select_option("Direct Wi-Fi")
    card.get_by_label("Internal note").fill(note)
    card.get_by_role("button", name="Save notes").click()
    expect(card.locator(".sheet-pane > [role=status]")).to_have_text("Saved.")
    assert records("SELECT team,link,note FROM customer_card WHERE id=3") == [("AP one", 2, note.strip())]
    expect(card.locator(".card-line")).to_contain_text("AP one")
    # Another method and reference, with a reason. The balance does not move.
    before = newest(3)
    tab(card, "Payments")
    card.get_by_role("button", name="Edit details").first.click()
    change = dialog("Edit details of receipt")
    change.get_by_label("Payment method").select_option("bKash")
    change.get_by_label("Reference").fill("9AB7XYZ123")
    change.get_by_role("button", name="Save details").click()
    expect(change.get_by_role("status")).to_have_text("Enter a short reason.")
    change.get_by_label("Reason for the change").fill("wrong method")
    change.get_by_role("button", name="Save details").click()
    expect(card.locator(".folio-row").first).to_contain_text("bKash · 9AB7XYZ123 · Edited")
    assert newest(3) == before and records("SELECT method,reference,reason FROM receipt_edit WHERE id=3") == [(2, "9AB7XYZ123", "wrong method")]
    card.get_by_role("button", name="Receipt #").first.click()
    paper = dialog("পেমেন্ট রসিদ")
    expect(paper).to_contain_text("9AB7XYZ123")
    paper.get_by_role("button", name="Close").click()
    for name, text in (("Billing", "Total due"), ("Devices", "Device history"), ("Usage", "This month"), ("Activity", "Customer added")):
        tab(card, name)
        expect(card.locator(".sheet-pane")).to_contain_text(text)
    # The same transaction in a request of another customer is pointed out.
    nav("Overview")
    tell((57, 100, "X", "0000", 0, 2, "9AB7XYZ123"))
    page.get_by_role("button", name="Refresh").first.click()
    expect(page.locator(".claims .repeated")).to_be_visible()
    expect(desk.locator(".folio-list").first).to_contain_text("payment to check")
    tell()

    # Two customers at once: more days, a speed limit, a group and a note.
    nav("Customers")
    page.locator("#find").fill("")
    page.get_by_role("button", name="Select customers").click()
    for id in ("KH-004", "KH-005"):
        page.locator("article.customer").filter(has_text=id).locator(".choose input").check()
    ends = [newest(id)[1] for id in (4, 5)]
    page.get_by_role("button", name="Edit selected plans").click()
    batch = dialog("Edit 2 plans")
    for name, value in (("Extend by days", "3"), ("Speed limit in Mbps", "20"), ("Group,", "Family"), ("Add to the internal note", "together")):
        batch.get_by_label(name).fill(value)
    batch.get_by_role("button", name="Review changes").click()
    expect(batch).to_contain_text("2 plans will change. Speed, group and note change for 2 customers.")
    expect(batch.locator(".batch-list")).to_contain_text("Group none → Family")
    batch.get_by_role("button", name="Confirm changes").click()
    expect(batch).to_have_count(0, timeout=20000)
    expect(desk).to_be_visible(timeout=20000)
    day = lambda n: datetime.date(n // 10000, n // 100 % 100, n % 100)
    assert [(day(newest(id)[1]) - day(end)).days for id, end in zip((4, 5), ends)] == [3, 3]
    assert records("SELECT id,team,note FROM customer_card WHERE id IN (4,5) ORDER BY id") == [(4, "Family", "together"), (5, "Family", "together")]
    nav("Customers")
    page.get_by_role("button", name="Groups").click()
    groups = dialog("Groups")
    expect(groups.locator(".folio-row")).to_have_count(3)
    groups.get_by_role("button", name="Family").click()
    expect(listing.locator(".dues-row")).to_have_count(2, timeout=20000)

    # Less than a month: the money waits as credit, and the owner can let the customer go on for its days.
    nav("Customers")
    page.locator("#find").fill("KH-041")
    card = page.locator("article.customer").filter(has_text="KH-041")
    card.locator(".quick").click()
    card.get_by_label("Amount", exact=True).fill("200")
    card.get_by_label("Reference").fill("9AB7XYZ123")
    card.get_by_role("button", name="Review payment").click()
    expect(card.locator(".repeated")).to_contain_text("This reference was used before: KH-003")
    card.get_by_role("button", name="Confirm", exact=True).click()
    fee = newest(41)[5]
    days = 200 * 30 // fee
    card.get_by_role("button", name=f"Keep the internet on for {days} days").click()
    later = page.get_by_role("dialog", name="Pay next month")
    expect(later.get_by_label("Last day with internet")).to_have_value(str(today + datetime.timedelta(days=days - 1)))
    later.get_by_role("button", name="Confirm").click()
    expect(message).to_contain_text("Internet until")
    tab(card, "Billing")
    expect(card.locator(".sheet-pane")).to_contain_text("1 promise")
    page.locator("#find").fill("")

    # The report down to every payment, and the settings that the owner wants.
    nav("Billing")
    page.get_by_role("button", name="Business report", exact=True).click()
    report = dialog("Business report")
    report.get_by_role("button", name="Payments in detail").click()
    expect(report.locator(".report-deep h3")).to_have_text(["By day", "By customer", "Customers"])
    with page.expect_download() as got:
        report.get_by_role("button", name="Export payments").click()
    table = Path(got.value.path()).read_text("utf-8-sig")
    assert "9AB7XYZ123" in table and table.startswith('"Date","Entry date"'), table[:200]
    report.get_by_role("button", name="Close").click()
    page.get_by_role("button", name="Billing settings", exact=True).click()
    rules = dialog("Billing settings")
    rules.get_by_role("button", name="Use the recommended settings").click()
    expect(rules.get_by_label("Paid-through day")).to_have_value("30")
    expect(rules.get_by_label("Grace last day next month")).to_have_value("5")
    expect(rules.get_by_role("button", name="Save billing settings")).to_be_enabled()
    rules.get_by_role("button", name="Close").click()
    page.get_by_role("button", name="Count active sessions").click()
    expect(page.locator("#billing")).to_contain_text("Only this browser is signed in.")

    # A name for a device, and the list of old conflicts.
    nav("Devices")
    page.locator("#nearby article").first.get_by_role("button", name="Name", exact=False).last.click()
    naming = dialog("Name of the device")
    naming.get_by_label("Name of the device").fill("AP roof")
    naming.get_by_role("button", name="Save").click()
    expect(page.locator("#nearby article").filter(has_text="AP roof")).to_have_count(1)
    page.get_by_role("button", name="Conflicts", exact=True).click()
    old = dialog("Network conflicts")
    expect(old).to_contain_text("No conflict on record.")
    old.get_by_role("button", name="Close").click()
    for width in (320, 1440):
        page.set_viewport_size({"width": width, "height": 1000})
        for name in ("Billing", "Overview", "Customers"):
            page.evaluate("name => [...document.querySelectorAll('#views button')].find(b => b.textContent === name).click()", name)
            page.wait_for_timeout(700)
            assert page.evaluate("document.documentElement.scrollWidth <= innerWidth"), (width, name)
    print("PASS business: summary, tabs, notes, corrected receipt, groups, two customers at once, part payment, report, settings and device names", flush=True)


def arranged(page, expect, nav):
    """The order of the pages: the Overview as the owner wants it, data of customers, ways back, named parts, unsaved changes and data of devices."""
    # The order that the owner chose on 2027-01-01, on a phone and on a computer.
    nav("Overview")
    wanted = ["Customers and devices", "This month", "Customer speeds", "Needs attention", "Top customers", "Router health", "Network ports"]
    size = page.viewport_size
    for width in (386, 1280):
        page.set_viewport_size({"width": width, "height": 860})
        for name in wanted:
            expect(page.locator("#overview").get_by_role("heading", name=name, exact=True)).to_be_visible(timeout=20000)
        found = page.evaluate("""() => [...document.querySelectorAll('#overview h2')].filter(el => el.offsetParent)
            .map(el => [el.textContent, Math.round(el.getBoundingClientRect().top), Math.round(el.getBoundingClientRect().left)])""")
        found = [name for name, *_ in sorted(found, key=lambda one: one[1:]) if name != "Router" and not name.startswith("Cudy")]
        assert found[:7] == wanted, (width, found)
    page.set_viewport_size(size)
    # No box while all is well. A fault stands above everything and leads to its page.
    state, again = {"synced": "1", "storageFree": None}, page.locator("#overview").get_by_role("button", name="Refresh")
    with page.expect_response("**/api/status") as real:
        again.click()
    real = real.value.json()

    def told(route):
        status = json.loads(json.dumps(real))
        status["router"]["synced"] = state["synced"]
        status["router"]["storageFree"] = state["storageFree"] or status["router"]["storage"]
        status["router"]["memoryFree"] = status["router"]["memory"]
        for link in status["links"]:
            link["state"] = "up"
        route.fulfill(json=status)
    page.route("**/api/status", told)
    strip = page.locator(".fault-strip")
    again.click()
    expect(strip.locator("button:visible", has_text=re.compile("Clock|Storage|Memory|Internet"))).to_have_count(0)
    state.update(synced="0", storageFree="1")
    again.click()
    expect(strip).to_contain_text("Not synchronized")
    strip.get_by_role("button", name="Storage").click()
    expect(page.locator("#database")).to_be_visible()
    page.unroute("**/api/status")

    # Copies in Google Drive: a word on Backups, and a box only when none came for long.
    def copies(on, failed, last):
        frame = f"{on:02x}00{failed:02x}" + "".join(f"{n:016x}" for n in (last, last, 4096))
        page.route("**/api/drive-state", lambda route: route.fulfill(json={"frame": frame}))
    nav("Overview")
    late = strip.get_by_role("button", name="Copies in Google Drive")
    backups = page.get_by_role("dialog", name="Billing backups")
    moment = int(time.time())
    for on, failed, last, shown, text in ((0, 0, 0, False, "Google Drive: off"), (1, 0, moment - 3600, False, "whole router: last copy"),
                                          (1, 1, moment - 3600, False, "The last try did not work"), (1, 1, 0, True, "no copy yet"), (1, 0, moment - 200000, True, "last copy")):
        copies(on, failed, last)
        with page.expect_response("**/api/drive-state"):
            again.click()
        (expect(late).to_be_visible if shown else expect(late).to_be_hidden)()
        if shown:
            late.click()
        else:
            page.evaluate("() => backupButton.click()")
        expect(backups).to_contain_text(text)
        backups.get_by_role("button", name="Close", exact=True).click()
        page.unroute("**/api/drive-state")
    with page.expect_response("**/api/drive-state"):
        again.click()
    expect(late).to_be_hidden()

    # What each customer used today stands in the list, the same as in the sheet. Not read is not zero.
    nav("Customers")
    first = page.locator("article.customer:visible", has=page.locator(".spent:visible")).first
    expect(first.locator(".spent b")).to_have_text(re.compile(r"^<?\d+\.\d\d [GT]B$"), timeout=20000)
    assert first.locator(".spent b").text_content() == first.locator(".today strong").text_content()
    page.route("**/api/usage-totals", lambda route: route.fulfill(json={"frame": "00"}))
    page.evaluate("() => readCards(true)")
    expect(first.locator(".spent b")).to_have_text("—")
    page.unroute("**/api/usage-totals")
    page.evaluate("() => readCards(true)")
    expect(first.locator(".spent b")).not_to_have_text("—")

    # A filter, the scroll and the pressed button are still there after a customer was open.
    nav("Customers")
    page.locator("#accountState").select_option("Grace")
    expect(page.locator("#matches")).to_contain_text("found")
    found = page.locator("#matches").inner_text()
    row = page.locator("article.customer:visible").last
    row.get_by_role("button", name=re.compile("^Open")).first.click()
    expect(page.locator(".sheet-box:visible")).to_be_visible()
    # The name, the tabs and Pay stay in place while the text below scrolls.
    head = page.locator(".sheet-top:visible")
    top = head.bounding_box()["y"]
    page.locator(".sheet-box:visible").evaluate("el => { el.scrollTop = 400; }")
    assert abs(head.bounding_box()["y"] - top) < 30
    page.keyboard.press("Escape")
    expect(page.locator(".sheet-box:visible")).to_have_count(0)
    expect(page.locator("#accountState")).to_have_value("Grace")
    expect(page.locator("#matches")).to_have_text(found)
    page.locator("#accountState").select_option("")

    # Devices: a filter stays while the customer behind a row is open, and closing leads back.
    nav("Devices")
    devices = page.locator("#nearby")
    assigned = devices.get_by_role("group", name="With or without a customer").get_by_role("button", name=re.compile("^Assigned"))
    assigned.click()
    cards = devices.locator("article")
    expect(cards.first).to_contain_text("Kept total", timeout=20000)
    expect(cards.first).to_contain_text("GB")
    expect(devices).to_contain_text(re.compile(r"Data: this month, \d\d/\d\d/\d{4}"))
    count = cards.count()
    cards.first.get_by_role("button", name=re.compile("^Show customer")).click()
    expect(page.locator(".sheet-box:visible")).to_be_visible()
    page.keyboard.press("Escape")
    expect(devices).to_be_visible()
    expect(assigned).to_have_attribute("aria-pressed", "true")
    expect(cards).to_have_count(count)
    # An answer that failed is said. It never looks like zero.
    page.route("**/api/device-totals", lambda route: route.fulfill(json={"frame": "00ff"}))
    devices.get_by_label("Data in").select_option("Today")
    expect(devices).to_contain_text("could not be read")
    expect(cards.first).not_to_contain_text("0.00")
    page.unroute("**/api/device-totals")
    devices.get_by_label("Data in").select_option("This month")
    expect(devices).to_contain_text("Data: this month")

    # Usage: what the numbers cover stands with them, and a later page of days keeps the period.
    nav("Usage")
    totals = page.locator("#totals")
    expect(totals.locator("figure svg > g")).not_to_have_count(0)
    expect(totals.locator("figure.usage-chart")).to_contain_text(re.compile("GB|MB"))
    table = totals.locator(".usage-table")
    totals.get_by_role("button", name="← Previous period").click()  # A whole month, whatever day it is.
    expect(table.locator("tbody tr")).to_have_count(10)
    before = table.locator("tbody tr").first.inner_text()
    table.get_by_role("button", name=re.compile("Older|Next")).first.click()
    expect(table.locator("tbody tr").first).not_to_have_text(before)
    assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")

    # Rare steps stand apart. Receipts are only selected after that was asked for.
    nav("Billing")
    billing = page.locator("#billing")
    parts = billing.get_by_role("navigation", name="Parts of this page")
    expect(billing.get_by_role("button", name="Delete selected")).to_be_hidden()
    parts.get_by_role("button", name="Go to Settings and rare steps").click()
    expect(billing.get_by_role("heading", name="Settings and rare steps")).to_be_in_viewport()

    # System: what is not saved is named and can be taken back, without asking the router.
    nav("System")
    line = page.locator("#line")
    draft, down = line.locator(".draft-bar"), line.get_by_label("Download, Mbit/s")
    expect(line).to_be_visible(timeout=20000)
    expect(draft).to_be_hidden()
    was = down.input_value()
    down.fill("123")
    expect(draft).to_contain_text(f"Download: {was or 'empty'} to 123")
    draft.get_by_role("button", name="Undo edits").click()
    expect(down).to_have_value(was)
    expect(draft).to_be_hidden()

    # An answer that comes while the owner types does not take the edit away.
    late = []  # Only the first one waits. Each opening of the page can read once.
    page.route("**/api/line", lambda route: route.continue_() if late else late.append(route))
    nav("Overview")
    nav("System")
    end = time.monotonic() + 20
    while not late:
        assert time.monotonic() < end
        page.wait_for_timeout(50)
    down.fill("124")
    late[0].continue_()
    expect(line.get_by_role("status")).not_to_have_text("Checking…", timeout=20000)  # The router takes one question at a time.
    page.unroute("**/api/line")
    expect(down).to_have_value("124")
    draft.get_by_role("button", name="Undo edits").click()
    expect(down).to_have_value(was)
    expect(draft).to_be_hidden()

    # Router test: the result with its time, and from a point that is not in order to its page.
    nav("Router test")
    result = page.locator(".test-result")
    expect(result).to_contain_text(re.compile(r"Tested at \d\d:\d\d:\d\d"), timeout=30000)
    page.locator("#test .check-steps").get_by_role("button", name="Services").first.click()
    expect(page.locator("#system")).to_be_visible()
    nav("Overview")
    print("PASS order of the pages: the Overview, faults only, data of each customer, ways back, data of each device, named parts, unsaved edits, test result", flush=True)


def telegram(page, expect, lab):
    """The card of the bot. The bot itself is tested in bot.py: here its two files are written as it writes them."""
    card, saved = page.locator("#telegram"), lab / "state/telegram.bot"
    system = page.locator("#system")
    press = lambda name: card.get_by_role("button", name=name, exact=True).click()

    def says(mode, text):
        beat = int(time.clock_gettime(time.CLOCK_BOOTTIME))
        fresh = lab / "run/bot.state.new"
        fresh.write_bytes(struct.pack("<8sqq40s", b"KBOTST1", mode, beat, b"kahaf_test_bot"))
        fresh.chmod(0o600)
        fresh.rename(lab / "run/bot.state")
        system.get_by_role("button", name="Refresh").first.click()
        expect(card).to_contain_text(text)

    expect(card).to_contain_text("@BotFather")
    expect(card.get_by_role("button", name="Disconnect bot")).to_be_hidden()
    card.get_by_label("Bot token").fill("hello")
    press("Connect")
    expect(card).to_contain_text("This is no bot token")
    assert not saved.exists()
    token = "123456789:" + "A" * 35
    card.get_by_label("Bot token").fill(token)
    press("Connect")
    expect(card).to_contain_text("starting")
    assert token.encode() in saved.read_bytes() and saved.stat().st_mode & 0o777 == 0o600
    assert card.locator("input").input_value() == "" and token not in page.content()
    says(3, "Open @kahaf_test_bot in Telegram")
    code = card.get_by_label("Code", exact=True)
    first = code.inner_text()
    assert re.fullmatch(r"\d{3} \d{3}", first)
    press("New code")
    expect(code).not_to_have_text(first)

    def link():
        row = bytearray(saved.read_bytes())
        row[144:168] = bytes(24)
        row[168:176] = (5).to_bytes(8, "little")
        name = "Owner <b>".encode()
        row[176:176 + len(name)] = name
        saved.write_bytes(row)

    link()
    says(3, "answers only Owner <b>.")
    expect(code).to_be_hidden()
    says(5, "does not reach Telegram")
    says(6, "Another program uses this bot")
    says(4, "does not accept this token")
    expect(card.get_by_label("Bot token")).to_be_visible()
    says(3, "answers only Owner <b>.")
    press("Link another account")
    page.get_by_role("dialog", name="Link another account").get_by_role("button", name="Continue").click()
    expect(code).to_be_visible()
    press("Disconnect bot")
    page.get_by_role("dialog", name="Disconnect bot").get_by_role("button", name="Disconnect").click()
    expect(card).to_contain_text("The bot is disconnected.")
    assert not saved.exists()
    print("PASS Telegram bot card: token, code, account, troubles, another account, disconnect", flush=True)


def browse(origin, secret):
    from playwright.sync_api import sync_playwright, expect
    from billing_flow import chrome
    from pathlib import Path
    build = Path(secret).parent.parent
    with sync_playwright() as pw, chrome(pw, build / "lab/tls/server.crt", False) as browser:
        page = browser.new_context(viewport={"width": 1440, "height": 1000}, timezone_id="Asia/Dhaka").new_page()
        broken, asked = [], []
        page.on("pageerror", lambda e: broken.append(str(e)))
        page.on("request", lambda r: r.url.endswith("/api/live") and asked.append(time.monotonic()))
        page.goto(origin)
        page.locator("#password").fill(Path(secret).read_text())
        page.get_by_role("button", name="Sign in").click()
        overview = page.locator("#overview")
        rows = overview.locator(".speed-list button")
        expect(rows).to_have_count(5)
        def nav(name):
            shut(page)
            page.locator("#views .nav-group button").filter(has_text=re.compile(f"^{name}")).first.click()
        speeds = lambda i: [float(v) for v in rows.locator("b").all_inner_texts()[i::2]]
        # Nobody watched before: up to 1 s until the collector notices the page, two readings
        # 3 s apart, and the question of the page 3 s later at most. 5 s were too few at times.
        expect(rows.locator("b")).to_have_text([re.compile("^[0-9.]+$")] * 10, timeout=12000)
        assert speeds(0) == sorted(speeds(0), reverse=True) and speeds(0)[0] > 1.5
        shown = [float(v) for v in overview.locator(".live-duo strong").evaluate_all("e => e.map(e => parseFloat(e.textContent))")]
        assert 25 < shown[0] < 32 and 2 < shown[1] < 5, shown
        # The river is drawn from the readings: a curve, closed at the lower edge.
        expect(overview.locator(".live-plot .area")).to_have_attribute("d", re.compile("^M.+C.+V.+H.+Z$"))

        # The line is found by its route, the sockets with their speeds.
        expect(overview.locator(".hero")).to_contain_text("WAN link up")
        expect(overview.locator("#ports .ports > div")).to_have_text(
            ["LAN 11000 MbpsGigabit", "LAN 2100 MbpsBelow gigabit", "LAN 3No cable", "LAN 41000 MbpsGigabit", "WAN1000 MbpsGigabit"])
        shown = page.evaluate("""() => {
            const link = {role:"wan", state:"up", name:"pppoe-wan", received:"1", sent:"1"}, router = new Proxy({}, {get:() => null});
            const others = ["management", "customer"].map(role => ({...link, role, name:role}));
            const see = line => {
                renderOverview({router, links:[...others, line], customers:router, ports:[{name:"eth1", state:"off", speed:0}, {name:"lan1", state:"up", speed:100, half:true}, {name:"lan2", state:"up", speed:0}]});
                return [document.querySelector(".hero .chip").textContent, portList.textContent];
            };
            return [see(link), see({...link, state:"unset", name:null})];
        }""")
        ports = "eth1Switched offLAN 1100 MbpsHalf duplexLAN 2ConnectedSpeed unknown"
        assert shown == [["WAN link up · PPPoE", ports], ["No internet line found", ports]], shown
        overview.get_by_role("button", name="Refresh").click()
        expect(overview.locator(".hero")).to_contain_text("Cudy WR3000S v1")

        overview.get_by_label("Sort customer speeds by").select_option("up")
        assert speeds(1) == sorted(speeds(1), reverse=True)
        # Under a pointer the rows stay where they are.
        order = rows.locator("small").all_inner_texts()
        rows.nth(2).hover()
        page.wait_for_timeout(3500)
        assert rows.locator("small").all_inner_texts() == order

        rows.first.click()
        dialog = page.locator("#liveDetails")
        expect(dialog.locator(".speed-part").first).to_contain_text("↓")
        expect(dialog.locator(".live-duo strong").first).to_contain_text(re.compile(r"\d"))
        page.keyboard.press("Escape")
        expect(dialog).to_have_count(0)

        # Paused or hidden, the page asks for nothing.
        overview.get_by_role("button", name="Pause").click()
        expect(rows.first).to_contain_text("—")
        count = len(asked)
        page.wait_for_timeout(4500)
        assert len(asked) == count
        overview.get_by_role("button", name=re.compile("Resume|Continue")).click()
        expect(rows.locator("b")).to_have_text([re.compile("^[0-9.]+$")] * 10)
        count = len(asked)
        page.evaluate("Object.defineProperty(document, 'hidden', {value:true, configurable:true}); document.dispatchEvent(new Event('visibilitychange'))")
        page.wait_for_timeout(5000)
        assert len(asked) <= count + 1
        page.evaluate("delete document.hidden; document.dispatchEvent(new Event('visibilitychange'))")
        page.wait_for_timeout(1500)
        assert len(asked) > count
        print("PASS overview: measured speeds, order under a pointer, details, pause and a hidden page", flush=True)

        nav("System")
        monitor = page.locator("#monitor")
        fields = monitor.locator("select")
        fields.nth(0).select_option("1")
        monitor.get_by_role("button", name="Save settings").click()
        expect(monitor).to_contain_text("every 1 s")
        nav("Overview")
        expect(overview.locator(".live-state").first).to_contain_text("every 1 s")
        del asked[:]
        page.wait_for_timeout(5200)
        gaps = [b - a for a, b in zip(asked, asked[1:])]
        assert 4 <= len(asked) <= 7 and min(gaps) > .5, asked
        nav("System")
        monitor.get_by_role("button", name="Restore defaults").click()
        expect(monitor).to_contain_text("every 3 s")
        print("PASS a new interval works at once, without a restart, and one request waits for the other", flush=True)

        telegram(page, expect, build / "lab")

        # Quick find in 60 customers, with the keyboard only.
        for text, want in (("KH-041", "KH-041"), ("01711001507", "KH-011"), ("02:ab:cd:00:0b:01", "KH-011")):
            page.keyboard.press("Control+k")
            finder = page.locator("#finder")
            finder.locator("input").fill(text)
            expect(finder.locator(".hit").first).to_contain_text(want)
            page.keyboard.press("Escape")
            expect(finder).to_have_count(0)
        page.keyboard.press("Control+k")
        page.locator("#finder input").fill("database")
        expect(page.locator("#finder .hit").first).to_contain_text("Database")
        page.keyboard.press("Enter")
        expect(page.locator("#database")).to_be_visible()
        print("PASS quick find by number, phone, MAC and page, keyboard only", flush=True)

        # Guest codes: on the card of a free customer, random or typed, never twice.
        nav("Customers")
        def customer(text):
            shut(page)
            page.locator("#find").fill(text)
            found = page.locator("article.customer:visible").filter(has_text=text)
            expect(found).to_have_count(1)
            found.locator(".open").click()
            expect(found.locator(".sheet")).to_be_visible()
            return found
        def code(text, name):
            strip = customer(text).locator(".guest-code")
            strip.get_by_role("button", name=name).click()
            box = page.get_by_role("dialog", name="Guest code")
            return strip, box, box.get_by_label("Guest code"), box.get_by_role("button", name="Save code")
        expect(customer("KH-006").locator(".guest-code")).to_have_count(0)
        strip, box, field, save = code("KH-007", "Create")
        first = field.input_value()
        assert re.fullmatch("[A-HJKMNP-Z2-9]{6}", first), first
        box.get_by_role("button", name="New code").click()
        assert field.input_value() != first
        for bad in ("abc", "AB_12", "toolong7"):
            field.fill(bad)
            save.click()
            expect(box.get_by_role("status")).to_have_text("Enter 4 to 6 letters or numbers.")
        field.fill("rahim")
        save.click()
        expect(box).to_have_count(0)
        expect(strip.locator("code")).to_have_text("RAHIM")
        page.context.grant_permissions(["clipboard-read", "clipboard-write"])
        strip.get_by_role("button", name="Copy").click()
        expect(strip.get_by_role("button", name="Copied")).to_be_visible()
        assert page.evaluate("navigator.clipboard.readText()") == "RAHIM"
        strip, box, field, save = code("KH-039", "Create")
        field.fill("Rahim")
        save.click()
        expect(box.get_by_role("status")).to_have_text("Another customer has this code. Choose a different one.")
        field.fill("২০২৬")
        save.click()
        expect(strip.locator("code")).to_have_text("2026")
        strip, box, field, save = code("KH-039", "Change")
        box.get_by_role("button", name="Remove code").click()
        expect(strip.locator("code")).to_have_text("None")

        # With a new customer: only while the fee is 0.
        shut(page)
        page.get_by_role("button", name="Add customer").click()
        box = page.get_by_role("dialog", name="Customer details")
        box.get_by_label("Full name").fill("Guest room")
        box.get_by_label("Device limit").fill("4")
        own = box.locator(".guest-box")
        expect(own).to_be_hidden()
        box.get_by_label("Monthly fee").fill("0")
        expect(own.get_by_label("Give this customer a guest code")).to_be_checked()
        field = own.get_by_label("Guest code", exact=True)
        review = box.get_by_role("button", name="Review details")
        field.fill("no")
        review.click()
        expect(box.get_by_role("status")).to_have_text("Guest code: enter 4 to 6 letters or numbers.")
        field.fill("RAHIM")
        page.set_viewport_size({"width": 320, "height": 700})
        assert box.evaluate("e => e.scrollWidth <= e.clientWidth")
        page.set_viewport_size({"width": 1440, "height": 1000})
        review.click()
        expect(box.get_by_role("status")).to_contain_text("Guest code RAHIM")
        box.get_by_role("button", name="Confirm").click()
        # The customer is saved. The code is not, and the owner reads why.
        expect(page.locator("#message")).to_have_text(re.compile("Saved. Guest code not saved: Another customer has this code"))
        strip, box, field, save = code("Guest room", "Create")
        field.fill("K7M4PQ")
        field.press("Enter")
        expect(strip.locator("code")).to_have_text("K7M4PQ")
        # A customer that exists: the code is in the plan as soon as the fee is 0.
        def plan(text):
            found = customer(text)
            if found.locator(".manage").is_hidden():
                found.get_by_role("button", name="Manage").click()
            found.get_by_role("button", name="Plan and access").click()
            box = page.get_by_role("dialog", name="Customer details")
            return found.locator(".guest-code code"), box, box.locator(".guest-box"), box.get_by_role("button", name="Review details")
        shown, box, own, review = plan("KH-006")
        expect(own).to_be_hidden()
        box.get_by_label("Monthly fee").fill("0")
        expect(own.get_by_label("Give this customer a guest code")).to_be_checked()
        assert re.fullmatch("[A-HJKMNP-Z2-9]{6}", own.get_by_label("Guest code", exact=True).input_value())
        own.get_by_label("Guest code", exact=True).fill("karim1")
        review.click()
        expect(box.get_by_role("status")).to_contain_text("→ ৳0")
        expect(box.get_by_role("status")).to_contain_text("Guest code KARIM1")
        box.get_by_role("button", name="Confirm").click()
        expect(box).to_have_count(0)
        expect(shown).to_have_text("KARIM1")
        # Free already: the code alone, a used one, and none.
        shown, box, own, review = plan("KH-006")
        expect(own.get_by_label("Guest code", exact=True)).to_have_value("KARIM1")
        own.get_by_label("Guest code", exact=True).fill("K7M4PQ")
        review.click()
        expect(box.get_by_role("status")).to_have_text("Another customer has this code. Choose a different one.")
        own.get_by_label("Guest code", exact=True).fill("KARIM2")
        review.click()
        expect(box).to_have_count(0)
        expect(shown).to_have_text("KARIM2")
        shown, box, own, review = plan("KH-006")
        own.get_by_label("Give this customer a guest code").uncheck()
        review.click()
        expect(box).to_have_count(0)
        expect(shown).to_have_text("None")
        # Without the present codes the dialog says so, and the plan still opens.
        page.route("**/api/guest-codes", lambda route: route.fulfill(status=400, content_type="application/json", body="{}"))
        shown, box, own, review = plan("KH-006")
        expect(box).to_contain_text("The guest codes could not be read.")
        expect(own).to_have_count(0)
        box.get_by_role("button", name="Close").click()
        page.unroute("**/api/guest-codes")
        # No code is made without being asked for.
        shown, box, own, review = plan("KH-006")
        expect(own.get_by_label("Give this customer a guest code")).not_to_be_checked()
        expect(own.get_by_label("Guest code", exact=True)).to_be_hidden()
        box.get_by_role("button", name="Close").click()
        nav("Overview")
        nav("Customers")
        expect(customer("Guest room").locator(".guest-code code")).to_have_text("K7M4PQ")
        shut(page)
        page.locator("#find").fill("")
        print("PASS guest codes: typed and random ones, copied, refused twice, removed, and with a new free customer", flush=True)

        # The bill of the grace period: KH-011 pays 700 a month and is 1 to 4 days late, by the length of the last months.
        nav("Overview")
        due = overview.locator(".due").filter(has_text="KH-011")
        ended = [int(n) for n in re.search(r"(\d\d)/(\d\d)/(\d{4})", due.locator(".due-line").inner_text()).groups()]
        today = datetime.datetime.now(datetime.timezone(datetime.timedelta(hours=6))).date()
        days = (today - datetime.date(*ended[::-1])).days
        extra = (700 * days + 15) // 30
        assert 1 <= days <= 4, days
        expect(due.locator(".due-line")).to_contain_text(f"৳{700 + extra} due")
        due.get_by_role("button", name="Portal of").click()
        paper = page.locator("#portalPreview .portal-page")
        expect(paper.locator("section strong")).to_have_text(f"৳{700 + extra}")
        expect(paper).to_contain_text("মোট বিল")
        expect(paper).to_contain_text(f"বাড়তি {'০১২৩৪'[days]} দিনের বিল৳{extra}")
        page.locator("#portalPreview").get_by_role("button", name="Close").click()
        due.get_by_role("button", name="Pay bill of").click()
        quote = page.locator(".quote").filter(has_text="Due today")
        expect(quote).to_contain_text(f"Due today ৳{700 + extra} · Monthly fee ৳700 + overdue days ৳{extra}")
        note, amount = quote.get_by_role("status"), quote.get_by_label("Amount", exact=True)
        look = lambda: quote.get_by_role("button", name="Review payment").click()
        amount.fill("700")
        look()
        expect(note).to_contain_text("Not enough for a month")
        expect(note).to_contain_text(f"৳{extra} more is needed today.")
        quote.get_by_label("Calculate expiry").select_option("Without overdue days")
        expect(quote).to_contain_text("Due today ৳700 · Monthly fee ৳700 · No extra charge")
        look()
        expect(note).to_contain_text("Credit ৳0")
        expect(note).not_to_contain_text("verdue days")
        quote.get_by_label("Calculate expiry").select_option("Automatic")
        quote.get_by_role("button", name="1 month", exact=True).click()
        expect(amount).to_have_value(str(700 + extra))
        look()
        expect(note).to_contain_text(f"Overdue days ৳{extra} · Months added 1")
        expect(note).to_contain_text("Credit ৳0")
        quote.get_by_role("button", name="Confirm").click()
        card = page.locator("article").filter(has_text="KH-011")
        expect(card.locator(".billing")).to_contain_text(f"৳{700 + extra} · Months added 1")
        expect(card.locator(".billing")).to_contain_text(f"Overdue days ৳{extra}")
        expect(card.locator(".billing")).not_to_contain_text("Due today")
        expect(card).to_contain_text("Active")
        print("PASS overdue days: on the Overview, the customer page, in the payment and its history", flush=True)

        arranged(page, expect, nav)
        payments(page, expect, build / "lab/state", nav)
        wording(page, expect, build / "lab/state", nav)

        # The panel is English. Only names of customers, their initials and the customer's own page are not.
        names = set(page.evaluate("[...liveNames.values()]"))
        pages = page.locator("#views .nav-group button").all_inner_texts()
        for width in (1440, 1200, 1024, 801, 768, 390, 360, 320):
            page.set_viewport_size({"width": width, "height": 900})
            for name in pages:
                if name == "Backups":
                    continue
                page.evaluate("n => [...document.querySelectorAll('#views .nav-group button')].find(b => b.textContent === n).click()", name)
                page.wait_for_timeout(350)
                wide = page.evaluate("document.documentElement.scrollWidth - innerWidth")
                assert wide <= 0, (width, name, wide)
                cut = page.evaluate("""[...document.querySelectorAll('.tile, .tile > span, #exit, #theme button')]
                    .filter(e => e.offsetParent && e.clientWidth > 1 && e.scrollWidth > e.clientWidth + 1).map(e => e.textContent)""")
                assert not cut, (width, name, cut)
                if name == "Customers":  # The ring stands beside the days left, not above them.
                    beside = page.evaluate("""[...document.querySelectorAll('.customer .trip:has(>.ring)')].filter(e => e.offsetParent)
                        .map(e => e.children[0].getBoundingClientRect().right <= e.children[1].getBoundingClientRect().left)""")
                    assert beside and all(beside), (width, beside)
                if width == 1440:
                    page.wait_for_timeout(700)
                    text = page.evaluate("""() => { const copy = document.body.cloneNode(true);
                        copy.querySelectorAll('.portal-page, .badge, script').forEach(e => e.remove()); return copy.textContent; }""")
                    for one in names:
                        text = text.replace(one, "")
                    assert not BENGALI.search(text), (name, BENGALI.findall(text)[:20])
        # The pictures and letters came from the router itself. Gradients are part of the look since 0.71.0.
        look = page.evaluate("""performance.getEntriesByType('resource').filter(e => e.initiatorType === 'css').map(e => [e.name, e.responseStatus])""")
        assert all(url.startswith(page.url.split("/", 3)[0] + "//" + page.url.split("/", 3)[2] + "/look/") and status == 200 for url, status in look), look
        assert {url.rsplit(".", 1)[1] for url, _ in look} == {"webp", "woff2"}, look
        assert page.evaluate("[...document.fonts].filter(f => f.status === 'loaded').length") >= 2
        # The counters before the first answer: a longer word than any number.
        nav_js = "n => [...document.querySelectorAll('#views .nav-group button')].find(b => b.textContent.startsWith(n)).click()"
        page.evaluate(nav_js, "Overview")
        page.wait_for_timeout(500)
        wide = page.evaluate("""() => { for (const b of document.querySelectorAll('.tile b')) { b.textContent = 'Checking…'; b.className = 'missing'; }
            return document.documentElement.scrollWidth - innerWidth; }""")
        assert wide <= 0, wide
        print(f"PASS {len(pages) - 1} pages in English at 320 to 1440 px, nothing wider than the screen, pictures and letters from the router", flush=True)
        assert not broken, broken


def run(g):
    reader = Reader(g)
    reader.login()
    # The authenticated writer refuses malformed frames and stale policy edits.
    assert reader.ask(98, b"")[0] and reader.ask(99, b"")[0]
    defaults = reader.ask(98, bytes(16) + b"\xff")
    assert len(defaults) == 15 and defaults[0] == 0 and defaults[9:11] == bytes([1, 1]), defaults
    off = reader.ask(98, bytes(8) + defaults[1:9] + bytes([2]))
    assert not off[0] and off[9:11] == bytes([2, 2]), off
    assert reader.ask(98, bytes(8) + defaults[1:9] + bytes([1]))[0]
    restored = reader.ask(98, bytes(8) + off[1:9] + bytes([1]))
    assert not restored[0] and restored[9:11] == bytes([1, 1])
    listing = reader.ask(99, bytes(8))
    assert len(listing) == 3855 and listing[0] == 0 and listing[1] == 18 and listing[2] == 1
    measured(g, reader)
    saved = settings(g, reader)
    cadence(g, reader)
    restarted(g, reader, saved)
    subprocess.run(["nsenter", "-t", str(g["admin"].pid), "-n", "setpriv", f"--reuid={g['uid']}", f"--regid={g['gid']}", "--clear-groups",
                    sys.executable, __file__, "https://192.168.1.1:8443", g["home"] / "password"], check=True, timeout=320, env=g["env"])


if __name__ == "__main__":
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    browse(sys.argv[1], sys.argv[2])
