"""Drive both payment lab listeners with a real writer and disposable ledger."""
import http.client
import json
import re
import shutil
import sqlite3
import ssl
import subprocess
import sys
import time
from urllib.parse import urlsplit

from playwright.sync_api import sync_playwright, expect
from worker import Service


def sample_routes(page, samples):
    """The isolated writer has no portal texts. Answer with what the router's C code
    draws, in the frames of policy/wording.c, which tests/live_checks.py reads for real."""
    def field(text):
        data = text.encode()
        return len(data).to_bytes(2, "big")+data
    lines = [line.split("\t") for line in (samples/"words.tsv").read_text().splitlines()]
    words = bytes([len(lines)])+b"".join(
        bytes([int(group), int(place), int(hides)])+int(letters).to_bytes(2, "big")+field(label)+field(standard)+field("")
        for _, group, place, hides, letters, label, standard in lines)

    def answer(route):
        frame = bytes.fromhex(re.findall(r"[0-9a-f]{4,}", route.request.post_data)[0])
        if route.request.url.endswith("/api/words"):
            body = words
        else:
            html = (samples/f"sample-{frame[0] & 127}.html").read_text()
            body = html[html.index("<main"):].encode()
        at = int.from_bytes(frame[-2:], "big")
        mark = 2166136261
        for byte in body:
            mark = (mark ^ byte)*16777619 & 0xffffffff
        part = body[at:at+1604].ljust(1604, b"\0")
        route.fulfill(json={"frame":(len(body).to_bytes(2, "big")+mark.to_bytes(4, "big")+part).hex()})
    page.route(re.compile("/api/words(-page)?$"), answer)


def verify(folder, secret, native):
    state = folder / "state"
    db = state / "payments-lab.db"
    shutil.copyfile(state / "billing.db", db)
    db.chmod(0o600)
    writer = subprocess.Popen([folder.parent / "writer", "--isolated-writer", state, folder / "run"],
                              stdin=subprocess.DEVNULL)
    listener = None

    def revision():
        connection = sqlite3.connect(db.as_uri()+"?mode=ro", uri=True)
        try:
            return connection.execute("SELECT max(rev) FROM ledger WHERE id=1").fetchone()[0]
        finally:
            connection.close()

    try:
        client = Service(folder)
        for _ in range(200):
            assert writer.poll() is None
            if client.exchange(b"\x01\x09", 96) == (4, b""):
                break
            time.sleep(.04)
        else:
            raise AssertionError("writer not ready")
        command = ([folder / "payment-https", "lo", "-", "127.0.0.1"] if native else
                   [sys.executable, "host/server.py", "payments-lab", folder, "0"])
        listener = subprocess.Popen(command, stdout=subprocess.PIPE, text=True)
        origin = listener.stdout.readline().strip()
        assert origin.startswith("https://127.0.0.1:")
        address = urlsplit(origin)
        tls = ssl.create_default_context(cafile=str(folder / "server.crt"))

        def send(route, body, code, headers=None):
            defaults = {"Origin": origin, "Content-Type":
                        "application/octet-stream" if native else "application/json"}
            defaults.update(headers or {})
            conn = http.client.HTTPSConnection(address.hostname, address.port, context=tls, timeout=8)
            if native and isinstance(body, str):
                body = body.encode("utf-8")
            conn.request("POST", "/api/"+route, body if native else json.dumps(body), defaults)
            response = conn.getresponse()
            data = response.read()
            conn.close()
            assert response.status == code, (route, response.status, code)
            if code == 200:
                assert response.getheader("Cache-Control") == "no-store"
                return json.loads(data), response.getheader("Set-Cookie")

        raw = "1,4,375,pay,auto" if native else dict(owner="1", revision="4", amount="375",
                                                    op="pay", basis="auto")
        for route in ("pair-review","pair-check","pair-cancel","traffic-preview","traffic-check","traffic-cancel"):
            send(route,"01" if native else {"frame":"01"},400 if native else 404)
        send("usage", "1" if native else {}, 400 if native else 404)
        send("review", raw, 403)
        send("device-review", "1,1,0,,020000000001" if native else {}, 403)
        login, cookie = send("login", secret if native else {"password":secret.decode()}, 200)
        auth = {"Cookie":cookie.split(";")[0], "X-Kahaf-CSRF":login["csrf"]}
        one = "01" if native else {"frame":"01"}
        send("ledger-copy", one, 403, {"Cookie":auth["Cookie"]})
        send("ledger-copy", "00" if native else {"frame":"00"}, 400, auth)
        send("ledger-review", one, 400, auth)
        send("ledger-stage", "00"*16 if native else {"frame":"00"*16}, 400, auth)
        assert not (state/"ledger-copy").exists()
        start = "00"*10 if native else {"frame":"00"*10}
        send("portal-read", start, 403, {"Cookie":auth["Cookie"]})
        send("portal-read", "zz"*10 if native else dict(start,owner="1"), 400, auth)
        send("portal-confirm", "00"*16 if native else {"frame":"00"*16}, 400, auth)
        send("review", raw, 400 if native else 403, {**auth, "Origin":"null"})
        history = "0,0," if native else dict(owner="0", filter="0", next="")
        send("collection", history, 403, {"Cookie":auth["Cookie"]})
        send("collection", "0,3," if native else dict(history,filter="3"), 400, auth)
        initial, _ = send("collection", history, 200, auth)
        assert [r["revision"] for r in initial["rows"]] == ["4", "2", "1"]
        assert [r["reversed"] for r in initial["rows"]] == [False, True, True]
        assert initial["credit"] == "125" and not initial["next"]
        send("review", raw, 403, {**auth, "X-Kahaf-CSRF":"0"*64})
        send("review", raw+",x" if native else dict(raw, extra=True), 400, auth)
        def tagged(method, reference):
            return raw+","+method+","+reference if native else dict(raw,method=method,reference=reference)
        new = ("0,0,0,500,20260230,5,,Name" if native else
               dict(owner="0",version="0",cap="0",fee="500",end="20260230",grace="5",phone="",name="Name"))
        send("customer-review", new, 403, {"Cookie":auth["Cookie"]})
        send("customer-review", new, 400, auth)
        old = "1,4" if native else {"owner":"1", "revision":"4"}
        send("note", old, 403, {"Cookie": auth["Cookie"]})
        assert send("note", old, 200, auth)[0] == {"method":"", "reference":""}
        send("review", tagged("Invalid","test"), 400, auth)
        send("review", tagged("Cash","x"*65), 400, auth)
        send("review", tagged("Bank","ক"*64), 200, auth)
        entry, _ = send("review", raw, 200, auth)
        approval = entry["approval"]
        assert len(approval) == 32 and entry["revision"] == "5" and revision() == 4
        token = "1,"+approval if native else dict(owner="1", approval=approval)
        send("confirm", token, 403, {"Cookie":auth["Cookie"]})
        send("confirm", token+",375" if native else dict(token, amount="375"), 400, auth)
        send("logout", "-" if native else {}, 200, auth)
        send("confirm", token, 403, auth)
        assert revision() == 4

        with sync_playwright() as pw:
            browser = pw.chromium.launch(executable_path=shutil.which("google-chrome") or shutil.which("chromium"))
            page = browser.new_page(ignore_https_errors=True, viewport={"width":360,"height":780})
            sample_routes(page, folder/"samples")
            urls, errors = [], []
            page.on("request", lambda r: urls.append(r.url))
            page.on("pageerror", lambda e: errors.append(str(e)))
            page.goto(origin)
            expect(page.locator("html")).to_have_attribute("lang","en")
            expect(page.get_by_text("Compare backups",exact=True)).to_have_count(0)
            card = page.locator("article").first
            ledger = card.locator(".billing")

            def sign_in():
                page.locator("#password").fill(secret.decode())
                page.get_by_role("button", name="Sign in").click()
                expect(page.locator("article")).to_have_count(2)
                card.get_by_role("button", name="Billing history").click()

            def button(name):
                return ledger.get_by_role("button", name=name, exact=True)

            sign_in()
            expect(ledger).to_contain_text("Payment · #4")
            value = ledger.get_by_label("Amount")
            review = button("Review payment")
            confirm = button("Confirm")
            button("3 months").click()
            expect(value).to_have_value("1375")
            button("1 month").click()
            expect(value).to_have_value("375")
            review.click()
            expect(confirm).to_be_visible()
            button("Back").click()
            expect(confirm).to_have_count(0)
            review.click()
            expect(confirm).to_be_visible()
            value.fill("500")
            expect(confirm).to_have_count(0)
            assert revision() == 4
            for op, amount, label in (("pay","375","Payment · #5"), ("correct","500","Correction · #6"),
                                      ("undo",None,"Reversal · #7")):
                ledger.get_by_label("Transactions", exact=True).select_option(op)
                if amount:
                    value.fill(amount)
                    ledger.get_by_label("Payment method").select_option("bKash" if op=="pay" else "Bank")
                    ledger.get_by_label("Reference").fill("রসিদ, <tag> ৫" if op=="pay" else "Changed")
                else:
                    expect(value).to_be_hidden()
                review.click()
                expect(confirm).to_be_visible()
                expect(ledger).to_contain_text("Lab · #1")
                if op=="pay":
                    expect(ledger).to_contain_text("bKash · রসিদ, <tag> ৫")
                    assert not ledger.locator("tag").count()
                assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
                confirm.click()
                expect(ledger).to_contain_text(label)
            expect(ledger).to_contain_text("Credit ৳125")
            assert revision() == 7

            # Drop only the response after the real service has committed.
            def lose_reply(route):
                response = route.fetch(max_retries=0)
                assert response.status == 200
                route.abort()

            page.route("**/api/confirm", lose_reply, times=1)
            value.fill("375")
            review.click()
            confirm.click()
            expect(page.locator("#message")).to_contain_text("Outcome uncertain")
            assert revision() == 8
            sign_in()
            expect(ledger).to_contain_text("Payment · #8")
            page.get_by_role("button", name="Payment history").click()
            rows = page.locator(".receipt")
            expect(rows).to_have_count(3)
            expect(rows.first).to_contain_text("KH-001 · #8")
            expect(rows.nth(1)).to_contain_text("Reversed · Correction")
            connection = sqlite3.connect(db.as_uri()+"?mode=ro", uri=True)
            try:
                day = connection.execute("SELECT day FROM ledger WHERE id=1 AND rev=8").fetchone()[0]
            finally:
                connection.close()
            collected = 375 + (625 if day//100 == 202601 else 0)
            expect(page.locator(".collection-stats")).to_contain_text("Collected this month ৳"+str(collected))
            older = page.get_by_role("button",name="Older receipts")
            older.click()
            expect(rows.first).to_contain_text("KH-001 · #4")
            expect(older).to_be_hidden()
            status = page.get_by_label("Receipt status")
            status.select_option(label="Recorded")
            expect(rows).to_have_count(2)
            expect(rows.last).to_contain_text("KH-001 · #4")
            status.select_option(label="Reversed")
            expect(rows).to_have_count(3)
            older.click()
            expect(rows).to_have_count(1)
            expect(rows.first).to_contain_text("KH-001 · #1")
            owner = page.get_by_label("Receipt customer ID")
            owner.fill("9007199254740993")
            owner.press("Enter")
            expect(page.locator(".receipts")).to_contain_text("No matching receipts")
            owner.fill("KH-001")
            owner.press("Enter")
            expect(rows).to_have_count(3)
            assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
            query = page.get_by_label("Receipt search")
            for text in ("bKASH", "রসিদ, <tag>"):
                query.fill(text)
                query.press("Enter")
                expect(rows).to_have_count(1)
                expect(rows.first).to_contain_text("KH-001 · #5")
                expect(rows.first).to_contain_text("bKash · রসিদ, <tag> ৫")
                assert not rows.first.locator("tag").count()
            query.fill("Changed")
            query.press("Enter")
            expect(rows.first).to_contain_text("Bank · Changed")
            page.get_by_role("button", name="Payment history").click()
            add = page.get_by_role("button", name="Add customer")
            add.click()
            modal = page.get_by_role("dialog")
            name_field = modal.get_by_label("Full name")
            check = modal.get_by_role("button", name="Review details")
            accept = modal.get_by_role("button", name="Confirm")
            name_field.fill("বাংলা, এক")
            modal.get_by_label("Monthly fee").fill("0")
            check.click()
            expect(accept).to_be_visible()
            expect(modal).to_contain_text("KH-9007199254740994")
            name_field.fill("বাংলা, দুই")
            expect(accept).to_have_count(0)
            check.click()
            expect(accept).to_be_visible()
            assert page.evaluate("document.querySelector('dialog').scrollWidth <= document.querySelector('dialog').clientWidth")
            accept.click()
            expect(page.locator("article")).to_have_count(3)
            created = page.locator("article").last
            expect(created).to_contain_text("বাংলা, দুই")
            expect(created).to_contain_text("Free")
            expect(created).to_contain_text("Unlimited")
            created.get_by_role("button", name="Edit profile").click()
            expect(name_field).to_have_value("বাংলা, দুই")
            name_field.fill("বাংলা, তিন")
            modal.get_by_label("Device limit").fill("2")
            check.click()
            accept.click()
            expect(created).to_contain_text("বাংলা, তিন")
            expect(created).to_contain_text("Devices · 0 / 2")
            expect(created).to_contain_text("Free")
            created.get_by_role("button", name="Add device").click()
            mac = modal.get_by_label("New MAC address")
            mac.fill("02:ab:00:00:00:01")
            check.click()
            expect(modal).to_contain_text("device limit and current")
            mac.fill("02:fc:00:00:00:01")
            check.click()
            expect(accept).to_be_visible()
            mac.fill("02:fc:00:00:00:02")
            expect(accept).to_have_count(0)
            check.click()
            accept.click()
            devices = created.get_by_role("button", name="Devices · 1 / 2")
            devices.click()
            expect(created).to_contain_text("02:FC:00:00:00:02")
            created.get_by_role("button", name="Replace MAC").click()
            mac.fill("02-fc-00-00-00-03")
            check.click()
            accept.click()
            expect(modal).to_have_count(0)
            devices.click()
            expect(created).to_contain_text("02:FC:00:00:00:03")
            created.get_by_role("button", name="Detach device").click()
            check.click()
            expect(modal).to_contain_text("Detached")
            accept.click()
            expect(created).to_contain_text("Devices · 0 / 2")
            with sqlite3.connect(db.as_uri()+"?mode=ro", uri=True) as audit:
                assert audit.execute("SELECT action,device_id,old_mac,new_mac FROM audit "
                                     "WHERE owner=9007199254740994 AND action IN (3,4,5) "
                                     "ORDER BY version").fetchall() == [
                    (3,9007199254740994,None,"02FC00000002"),
                    (4,9007199254740994,"02FC00000002","02FC00000003"),
                    (5,9007199254740994,"02FC00000003",None)]
            terms = created.get_by_role("button", name="Plan and access")
            terms.click()
            fee = modal.get_by_label("Monthly fee")
            expect(fee).to_have_value("0")
            fee.fill("650")
            modal.get_by_label("Grace days").fill("-1")
            check.click()
            expect(accept).to_be_visible()
            modal.get_by_label("Block customer").check()
            expect(accept).to_have_count(0)
            check.click()
            expect(modal).to_contain_text("Fee ৳0 → ৳650")
            accept.click()
            expect(created).to_contain_text("Blocked")
            terms.click()
            expect(fee).to_have_value("650")
            expect(modal.get_by_label("Grace days")).to_have_value("-1")
            modal.get_by_label("Block customer").uncheck()
            modal.get_by_label("Mark as expired").check()
            check.click()
            accept.click()
            expect(created).to_contain_text("Expired")
            created.get_by_role("button",name="Billing history").click()
            expect(created).to_contain_text("Access policy / plan · #2")
            created.get_by_role("button", name="Older entry").click()
            expect(created).to_contain_text("Access policy / plan · #1")
            created.get_by_role("button", name="Older entry").click()
            expect(created).to_contain_text("Opening plan · #0")
            speed = created.get_by_role("button", name="Speed limits")
            speed.click()
            down = modal.get_by_label("Download", exact=True)
            up = modal.get_by_label("Upload", exact=True)
            priority = modal.get_by_label("Priority")
            expect(down).to_have_value("0")
            down.select_option("25")
            up.select_option("custom")
            custom = modal.get_by_label("Upload · Custom Mbps")
            custom.fill("0")
            check.click()
            expect(modal).to_contain_text("9999 Mbps")
            custom.fill("37")
            check.click()
            expect(accept).to_be_visible()
            priority.select_option("1")
            expect(accept).to_have_count(0)
            check.click()
            expect(modal).to_contain_text("25 Mbps · Upload 37 Mbps · High")
            accept.click()
            expect(modal).to_have_count(0)
            speed.click()
            expect(down).to_have_value("25")
            expect(custom).to_have_value("37")
            expect(priority).to_have_value("1")
            up.select_option("0")
            check.click()
            expect(modal).to_contain_text("Upload Unlimited")
            accept.click()
            expect(modal).to_have_count(0)
            created.get_by_role("button",name="Billing history").click()
            expect(created).to_contain_text("Access policy / plan · #2")
            open_portal = page.get_by_role("button", name="Billing portal", exact=True)
            open_portal.click()
            portal = page.locator(".portal-editor")
            phone = portal.get_by_label("Support phone")
            body = portal.get_by_label("Reminder message")
            expect(body).to_have_attribute("lang","bn")
            draft = "নতুন বার্তা <img>\n{name} · {bill}"
            portal.get_by_label("Network name").fill("সেবা নেট")
            body.fill(draft)
            portal.get_by_label("Expiry message").fill("নবায়ন করুন {date}")
            phone.fill("javascript:1")
            show = portal.get_by_role("button", name="Preview", exact=True)
            save = portal.get_by_role("button", name="Save", exact=True)
            save.click()
            expect(portal).to_contain_text("Check text and phone")
            phone.fill("+৮৮০ ১৭০০ ০০০০০০")
            show.click()
            shown = portal.locator("figure:not(.sky)")
            expect(shown).to_have_count(3)
            expect(shown.first).to_contain_text("নতুন বার্তা <img>\nরহিম উদ্দিন · ৳567", use_inner_text=True)
            expect(shown.first).to_contain_text("১০ সেকেন্ড পরে বন্ধ হবে")
            expect(portal.locator("img")).to_have_count(0)
            assert portal.evaluate("el => el.scrollWidth <= el.clientWidth")
            portal.get_by_label("Payment instructions").fill("যোগাযোগ করুন")
            expect(shown).to_have_count(0)
            # A placeholder goes where the cursor was.
            expiry, insert = portal.get_by_label("Expiry message"), portal.get_by_role("group", name="Insert into expiry text")
            expect(insert.get_by_role("button")).to_have_text(["Name", "Bill", "Due date", "Days passed"])
            expect(portal.get_by_role("group", name="Insert into reminder text").get_by_role("button")).to_have_text(
                ["Name", "Bill", "Due date", "Days passed", "Days left", "Last day"])
            expiry.fill("আগে পরে")
            expiry.evaluate("e => { e.focus(); e.setSelectionRange(4, 4) }")
            insert.get_by_role("button", name="Days passed").click()
            expect(expiry).to_have_value("আগে {days}পরে")
            expiry.fill("{left}")
            save.click()
            expect(portal).to_contain_text("Expiry texts cannot include {left}")
            expiry.fill("নবায়ন করুন {date}")
            seconds = portal.get_by_label("Close after")
            for wrong in ("4", "61", "7.5", ""):
                seconds.fill(wrong)
                save.click()
                expect(portal).to_contain_text("whole number from 5 to 60")
            seconds.fill("10")
            start, words = portal.get_by_label("New device title"), portal.get_by_label("New device message")
            standard = start.input_value()
            expect(start).to_have_value("আপনার ইন্টারনেট এখনও সচল হয়নি")
            expect(words).to_have_value("আপনার ইন্টারনেট সক্রিয় করতে যোগাযোগ করুন।")
            start.fill("স্বাগতম {name}")
            save.click()
            expect(portal).to_contain_text("New device texts cannot include")
            start.fill("স্বাগতম")
            texts = [body, portal.get_by_label("Expiry message"), words]
            kept = [field.input_value() for field in texts]
            for field in texts:
                field.fill("ক"*650)
            save.click()
            expect(portal).to_contain_text("All texts together are too long")
            for field, text in zip(texts, kept):
                field.fill(text)
            show.click()
            expect(shown.nth(2)).to_contain_text("স্বাগতম")
            save.click()
            expect(portal).to_have_count(0)

            def separators():
                store = sqlite3.connect(db)
                try:
                    return store.execute("SELECT payload FROM portal_settings").fetchone()[0].count("\x1f")
                finally:
                    store.close()
            assert separators() == 9
            open_portal.click()
            expect(start).to_have_value("স্বাগতম")
            start.fill(standard)
            save.click()
            expect(portal).to_have_count(0)
            assert separators() == 7  # The standard texts are not stored.
            open_portal.click()
            seconds.fill("25")
            save.click()
            expect(portal).to_have_count(0)
            assert separators() == 10
            open_portal.click()
            expect(seconds).to_have_value("25")
            expect(body).to_have_value(draft)
            show.click()
            expect(shown.first).to_contain_text("২৫ সেকেন্ড পরে বন্ধ হবে")
            seconds.fill("10")
            save.click()
            expect(portal).to_have_count(0)
            assert separators() == 7
            open_portal.click()
            expect(start).to_have_value(standard)
            expect(body).to_have_value(draft)
            expect(portal.get_by_label("Show customer phone")).not_to_be_checked()
            body.fill("পুরোনো খসড়া")
            other = sqlite3.connect(db)
            try:
                with other:
                    other.execute("UPDATE portal_settings SET revision=revision+1")
            finally:
                other.close()
            save.click()
            expect(portal).to_contain_text("Reopen if another user saved changes")
            portal.get_by_text("Close", exact=True).click()
            page.get_by_role("button", name="Backup", exact=True).click()
            box = page.locator(".ledger-editor")
            keep = box.get_by_text("Create backup", exact=True)
            compare = box.get_by_text("Review changes", exact=True)
            stage = box.get_by_text("Prepare separate copy", exact=True)
            expect(stage).to_be_hidden()
            keep.click()
            expect(box).to_contain_text("Backup saved")
            backup = state/"ledger-copy"/"ledger.db"
            candidate = state/"ledger-candidate"/"ledger.db"
            saved = backup.read_bytes()
            keep.click()
            expect(box).to_contain_text("Could not save a new backup")
            compare.click()
            expect(stage).to_be_visible()
            expect(box).to_contain_text("Settings and device names")
            expect(box).to_contain_text("separate traffic database")
            assert box.evaluate("el => el.scrollWidth <= el.clientWidth")
            box.get_by_text("Close", exact=True).click()
            expect(box).to_have_count(0)
            assert urls.count(origin+"/api/ledger-cancel")==1
            assert not candidate.exists()
            page.get_by_role("button", name="Backup", exact=True).click()
            compare.click()
            expect(stage).to_be_visible()
            other = sqlite3.connect(db)
            try:
                with other:
                    other.execute("UPDATE customer SET name='পরিবর্তন' WHERE id=1")
            finally:
                other.close()
            stage.click()
            expect(box).to_contain_text("Copy unavailable")
            assert not candidate.exists()
            compare.click()
            expect(stage).to_be_visible()
            expect(box.locator("section p").nth(1)).to_contain_text("Changed 1")
            before_stage = db.read_bytes()
            stage.click()
            expect(box).to_contain_text("Separate copy ready.")
            assert db.read_bytes()==before_stage and backup.read_bytes()==saved
            assert candidate.exists() and candidate.stat().st_mode & 0o077 == 0
            box.get_by_text("Close", exact=True).click()
            print("PASS authenticated English backup, stale review and separate recovery", "native" if native else "host")
            assert urls.count(origin+"/api/portal-confirm") == 4
            assert urls.count(origin+"/api/confirm") == 4
            assert all(url.startswith(origin+"/") and "?" not in url for url in urls)
            assert not page.evaluate("document.cookie || localStorage.length || sessionStorage.length")
            page.locator("#exit").click()
            expect(page.locator("#login")).to_be_visible()
            expect(page.locator(".receipts")).to_be_empty()
            assert not page.locator("article").count() and not errors
            browser.close()
        print("PASS reviewed rates, custom upload, priority and unlimited", "native" if native else "host")
        print("PASS reviewed plan, block, manual expiry and history", "native" if native else "host")
        print("PASS reviewed device attach, replace and detach", "native" if native else "host")
        print("PASS English enrollment with Bengali customer data, review invalidation, profile edit and large owner", "native" if native else "host")
        print("PASS payment method, reference, legacy receipt and search", "native" if native else "host")
        print("PASS monthly totals, receipt paging, status, exact owner and logout", "native" if native else "host")
        print("PASS English review, cancel, correction, reversal and lost response", "native" if native else "host")
    finally:
        if listener:
            listener.terminate()
            listener.wait(timeout=10)
        writer.terminate()
        writer.wait(timeout=10)

    # Transfer the closed disposable ledger only. The renderer sees no admin files.
    lab = folder / ("delivery-native" if native else "delivery-host")
    lab.mkdir(mode=0o700)
    assert not any(state.glob("payments-lab.db-*"))
    for label in ("ledger-copy","ledger-candidate"):
        (state/label).rename(folder / (label+("-native" if native else "-host")))
    db.rename(lab / "portal-lab.db")
    subprocess.run([folder / "portal_fixture"], cwd=lab, check=True, timeout=10)
    for station in (1, 2, 3):
        request = bytes([0,192,0,2,station+1,2,205,0,0,0,station])
        result = subprocess.run([folder / "portal_worker"], cwd=lab, input=request,
                                capture_output=True, timeout=10)
        if station == 3:
            assert result.returncode == 2 and not result.stdout
            continue
        assert result.returncode == 0, result.stderr
        size, output = result.stdout.split(b"\n", 1)
        html = output[int(size):].decode()
        assert "সেবা নেট" in html and "যোগাযোগ করুন" in html
        assert "0123456789" not in html and 'href="tel:+8801700000000"' in html
        if station == 1:
            assert "নতুন বার্তা &lt;img&gt;" in html and "গ্রাহক এক · ৳517" in html
        else:
            assert "নবায়ন করুন" in html and "{date}" not in html
    print("PASS 360px portal review and same-ledger customer delivery", "native" if native else "host")
