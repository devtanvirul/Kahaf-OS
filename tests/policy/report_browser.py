"""Loopback only, disposable report worker already running."""
import http.client
import json
import shutil
import ssl
import subprocess
import sys
from urllib.parse import urlsplit

from playwright.sync_api import sync_playwright, expect


def verify(folder, secret, query, big, native=False):
    key, cert = folder / "server.key", folder / "server.crt"
    subprocess.run(["openssl", "req", "-x509", "-newkey", "rsa:2048", "-nodes", "-days", "1",
                    "-subj", "/CN=127.0.0.1", "-addext", "subjectAltName=IP:127.0.0.1",
                    "-keyout", key, "-out", cert], stderr=subprocess.DEVNULL, check=True)
    key.chmod(0o600)
    tls = ssl.create_default_context(cafile=str(cert))
    command = ([folder / "report-https", "lo", "-", "127.0.0.1"] if native else
               [sys.executable, "host/server.py", "reports", folder, "0"])
    proc = subprocess.Popen(command,
                            stdout=subprocess.PIPE, text=True)
    try:
        origin = proc.stdout.readline().strip()
        assert origin.startswith("https://127.0.0.1:")
        host = urlsplit(origin)

        def request(code, data=query, headers=None, route="usage", method="POST"):
            conn = http.client.HTTPSConnection(host.hostname, host.port, context=tls, timeout=6)
            with_headers = {"Origin": origin, "Content-Type": "application/json"}
            if native:
                with_headers["Content-Type"] = "application/octet-stream"
                if route == "login":
                    data = data["password"]
                elif route == "logout":
                    data = "-"
                elif route.startswith(("pair-","traffic-")):
                    data = data["frame"]
                elif route == "quote":
                    data = ",".join(data[k] for k in ("owner", "value", "unit", "basis"))
                elif route == "billing":
                    data = data["owner"] + "," + data["before"]
                elif route == "customers":
                    data = data["after"]
                elif isinstance(data, dict):
                    data = ",".join(map(str, (data["kind"], data["owner"], data["device"],
                                              data["period"], -data["offset"], data["next"])))
            with_headers.update(headers or {})
            conn.request(method, "/api/" + route, data if data is None or isinstance(data, str) else json.dumps(data),
                         with_headers)
            res = conn.getresponse()
            payload = res.read()
            conn.close()
            assert res.status == code, (route, code, res.status)
            assert res.getheader("Cache-Control") == "no-store"
            assert "Access-Control-Allow-Origin" not in res.headers
            if code != 200:
                if native and code == 400 and not payload:
                    return {}, None
                assert payload == b"{}"
            return json.loads(payload), res.getheader("Set-Cookie")

        request(403)
        for route in ("review", "confirm", "collection", "note", "profile", "customer-review", "customer-confirm"):
            request(400 if native else 404, "1,0", route=route)
        request(400 if native else 404, None if native else query, method="GET")
        login, cookie = request(200, {"password": secret.decode()}, route="login")
        assert all(flag in cookie for flag in ("HttpOnly", "Secure", "SameSite=Strict"))
        auth = {"Cookie": cookie.split(";")[0], "X-Kahaf-CSRF": login["csrf"]}
        for key_name, value in (("Origin", "null"), ("Origin", "https://elsewhere.invalid"),
                                ("Host", "wrong.invalid"), ("Sec-Fetch-Site", "cross-site"),
                                ("X-Kahaf-CSRF", "0"*64), ("Cookie", "")):
            framing = key_name in ("Host", "Origin", "Sec-Fetch-Site")
            request(400 if native and framing else 403, headers={**auth, key_name: value})
        request(403, headers={"Cookie": auth["Cookie"]})
        request(400, '{"owner":"1","owner":"2"}', auth)
        if native:
            for invalid in ("devices,1,0,0,1,,ticket", "devices,1,0,0,1", "devices,1,0,0,1,00",
                            "chart,01,0,0,1,", "devices,1,1,0,1,", "chart,1,0,4,1,",
                            "chart,1,0,0,30001,", "chart,1,0,0,-1,", "unknown,1,0,0,1,"):
                request(400, invalid, auth)
            chart, _ = request(200, dict(query, kind="chart", device=str(big)), auth)
            assert chart["summary"]["up"] == str(big)
        else:
            request(400, dict(query, ticket="invalid"), auth)
        request(404, dict(query, owner="2"), auth)
        request(404, dict(query, owner=str(big), kind="chart", device=str(big)), auth)
        quote = dict(owner="1", value="2", unit="months", basis="paid")
        request(403, quote, {"Cookie": auth["Cookie"]}, "quote")
        for patch in (dict(value="121"), dict(value="0"), dict(value="02"),
                      dict(basis="fake"), dict(unit="years"), dict(value=str(2**63))):
            request(400, dict(quote, **patch), auth, "quote")
        estimate, _ = request(200, quote, auth, "quote")
        assert estimate["amount"] == "875" and estimate["credit"] == "0"
        assert estimate["end"] == "20270331" and estimate["revision"] == "4"
        request(404, dict(quote, owner="2"), auth, "quote")
        history = dict(owner="1", before="0")
        request(403, history, {"Cookie": auth["Cookie"]}, "billing")
        request(403, history, {**auth, "X-Kahaf-CSRF":"0"*64}, "billing")
        request(400, dict(history, owner="01"), auth, "billing")
        request(400, dict(history, before="-1"), auth, "billing")
        request(404, dict(history, owner="2"), auth, "billing")
        request(404, dict(history, before="6"), auth, "billing")
        account, _ = request(200, dict(history, owner=str(big)), auth, "billing")
        assert account["owner"] == str(big) and account["revision"] == account["amount"] == "0"
        first, _ = request(200, headers=auth)
        assert first["summary"]["total"] == str(big+91)
        assert request(200, {"after": "0"}, auth, "customers")[0]["id"] == "1"
        token = dict(query, next=first["next"])
        payment, _ = request(200, history, auth, "billing")
        assert payment["credit"] == "125" and payment["amount"] == "625"
        request(200, token, auth)
        request(400, token, auth)
        all_rows={"frame":"02"}
        request(403, all_rows, {**auth,"X-Kahaf-CSRF":"0"*64}, "traffic-preview")
        request(400, {"frame":"01"}, auth, "traffic-preview")
        result,_=request(200, all_rows, auth, "traffic-preview")
        assert len(result["frame"])==184
        key={"frame":result["frame"][:32]}
        request(200,key,auth,"traffic-cancel")
        request(400,key,auth,"traffic-check")
        pair = {"frame":"01"}
        request(403, pair, {**auth,"X-Kahaf-CSRF":"0"*64}, "pair-review")
        request(400, {"frame":"0100"}, auth, "pair-review")
        reply, _ = request(200, pair, auth, "pair-review")
        assert len(reply["frame"]) == 392
        handle = {"frame":reply["frame"][:32]}
        request(200, handle, auth, "pair-cancel")
        request(400, handle, auth, "pair-check")
        request(200, {}, auth, "logout")
        request(403, pair, auth, "pair-review")
        request(403, headers=auth)
        request(403, history, auth, "billing")
        request(403, quote, auth, "quote")

        with sync_playwright() as pw:
            browser = pw.chromium.launch(executable_path=shutil.which("google-chrome") or shutil.which("chromium"))
            page = browser.new_page(ignore_https_errors=True, viewport={"width": 360, "height": 780})
            requests, errors = [], []
            page.on("request", lambda r: requests.append(r.url))
            page.on("pageerror", lambda err: errors.append(str(err)))
            page.goto(origin)
            expect(page.locator("html")).to_have_attribute("lang","en")
            page.locator("#password").fill(secret.decode())
            page.get_by_role("button", name="Sign in").click()
            expect(page.locator("article")).to_have_count(2)
            impact=page.locator(".traffic-report")
            picked=page.get_by_role("button",name="Review selected traffic")
            expect(picked).to_be_disabled()
            page.get_by_text("Review traffic for all devices",exact=True).click()
            expect(impact).to_contain_text(f"Upload to remove {big+21} bytes")
            expect(impact).to_contain_text("removed 1 · Updated 0")
            impact.get_by_text("Close",exact=True).click()
            pair_button = page.get_by_role("button",name="Compare backups",exact=True)
            dialog = page.locator(".pair-report")
            pair_button.click()
            expect(dialog).to_contain_text("Comparison only")
            expect(dialog).to_contain_text("Dhaka dates")
            expect(dialog).to_contain_text("final day may be incomplete")
            expect(dialog.get_by_text(f"Upload {big+21} bytes",exact=True)).to_have_count(2)
            expect(dialog.get_by_text("Download 70 bytes",exact=True)).to_have_count(2)
            assert dialog.evaluate("el => el.scrollWidth <= el.clientWidth")
            dialog.get_by_text("Close",exact=True).click()
            expect(dialog).to_have_count(0)
            pair_button.click()
            dialog.get_by_text("Recheck",exact=True).click()
            expect(dialog).to_contain_text("No changes since comparison")
            dialog.get_by_text("Close",exact=True).click()
            expect(dialog).to_have_count(0)
            card = page.locator("article").first
            history_button = card.get_by_role("button", name="Billing history")
            history_button.click()
            ledger = card.locator(".billing")
            expect(ledger).to_contain_text("Payment · #4")
            expect(ledger).to_contain_text("Credit ৳125")
            expect(ledger).to_contain_text("31/01/2027")
            preview = ledger.get_by_role("button", name="Preview payment")
            value = ledger.get_by_label("Value to preview")
            result = ledger.locator("output")
            value.fill("125")
            preview.click()
            expect(result).to_contain_text("Months added 0 · Credit ৳250")
            ledger.get_by_label("Calculate from").select_option("months")
            expect(result).to_be_empty()
            value.fill("121")
            preview.click()
            expect(result).to_contain_text("1–120")
            value.fill("2")
            ledger.get_by_label("Renewal basis").select_option("paid")
            preview.click()
            expect(result).to_contain_text("৳875 · Months added 2 · Credit ৳0 · Paid through 31/03/2027")
            older = ledger.get_by_role("button", name="Older entry")
            for heading, detail in (("Reversal · #3", "Reverses #2"), ("Correction · #2", "Replaces #1"),
                                    ("Payment · #1", "৳500"), ("Opening plan · #0", "Credit ৳0")):
                older.click()
                expect(ledger).to_contain_text(heading)
                expect(ledger).to_contain_text(detail)
            expect(older).to_have_count(0)
            ledger.get_by_role("button", name="Latest entry").click()
            expect(ledger).to_contain_text("৳625")
            assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
            history_button.click()
            expect(ledger).not_to_contain_text("৳625")
            card.get_by_role("button", name="Data usage").click()
            panel = card.locator(".usage")
            expect(panel).to_contain_text(str(big+91) + " bytes")
            card.get_by_role("button", name="Devices · 7 / 8").click()
            expect(card.locator("code")).to_have_count(7)
            expect(panel).to_contain_text("Current MAC · 02:AB:00:00:00:01")
            old = panel.get_by_role("button", name="View timeline for device #2", exact=True)
            expect(old.locator("..")).to_contain_text("History · no current MAC")
            expect(old.locator("..")).not_to_contain_text("02:AB")
            panel.get_by_label("Select device #2",exact=True).check()
            more = panel.get_by_role("button", name="Next page")
            more.click()
            expect(panel).to_contain_text("Device #6")
            more.click()
            expect(panel).to_contain_text("Device #" + str(big))
            expect(more).to_be_hidden()
            assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
            panel.get_by_label(f"Select device #{big}",exact=True).check()
            expect(picked).to_contain_text("2/7")
            picked.click()
            expect(impact).to_contain_text(f"Upload to remove {big+2} bytes")
            expect(impact).to_contain_text("removed 0 · Updated 1")
            expect(impact).to_contain_text("Remaining upload across all customers 19 bytes")
            assert impact.evaluate("el => el.scrollWidth <= el.clientWidth")
            impact.get_by_text("Recheck",exact=True).click()
            expect(impact).to_contain_text("Totals rechecked")
            impact.get_by_text("Close",exact=True).click()
            page.get_by_text("Clear selection",exact=True).click()
            expect(picked).to_be_disabled()
            print("PASS English traffic impact across pages, exact counters and recheck", "native" if native else "host")
            details = panel.get_by_role("button", name=f"View timeline for device #{big}")
            expect(panel).to_contain_text("Current MAC · 02:AB:00:00:00:AA")
            expect(panel).not_to_contain_text("02:AB:00:00:00:07")
            details.click()
            back = panel.get_by_role("button", name="All devices")
            expect(panel).to_contain_text(str(big+10) + " bytes")
            expect(panel).to_contain_text("↓ 10 · ↑ " + str(big))
            expect(panel).not_to_contain_text(str(big+91) + " bytes")
            expect(panel.get_by_label("Breakdown")).to_be_hidden()
            assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
            earlier = panel.get_by_role("button", name="Previous period")
            later = panel.get_by_role("button", name="Next period")
            plot = panel.get_by_role("img")
            expect(plot.locator("rect")).to_have_count(2)
            expect(panel).to_contain_text("9007199.25 GB")
            expect(panel).to_contain_text("↓ Download <0.01 GB")
            expect(panel).to_contain_text("hourly data unavailable")
            earlier.click()
            expect(panel.get_by_label("Range")).to_have_value("2 periods ago")
            expect(panel).to_contain_text("No recorded data")
            expect(plot.locator("rect")).to_have_count(0)
            expect(plot).to_contain_text("?")
            later.click()
            expect(panel).to_contain_text(str(big+10) + " bytes")
            later.click()
            expect(back).to_be_enabled()
            expect(later).to_be_disabled()
            expect(panel.get_by_label("Range")).to_have_value("Current")
            earlier.click()
            expect(panel).to_contain_text(str(big+10) + " bytes")
            for period in ("Weekly", "Monthly", "Yearly"):
                panel.get_by_label("Period", exact=True).select_option(label=period)
                expect(more).to_be_visible()
                expect(plot.locator("g")).to_have_count(3)
                more.click()
                expect(plot.locator("g")).to_have_count(6)
                expect(back).to_be_enabled()
                expect(panel).to_contain_text(f"Device #{big}")
                expect(panel).not_to_contain_text("Account ·")
            panel.get_by_label("Range").select_option(label="Current")
            expect(back).to_be_enabled()
            expect(panel).to_contain_text(f"Device #{big}")
            panel.get_by_label("Period", exact=True).select_option(label="Daily")
            panel.get_by_label("Range").select_option(label="Previous")
            expect(panel).to_contain_text(str(big+10) + " bytes")
            back.click()
            expect(panel).to_contain_text(str(big+91) + " bytes")
            panel.get_by_role("button", name="View timeline for device #1", exact=True).click()
            expect(panel).to_contain_text("11 bytes")
            expect(panel).not_to_contain_text(str(big))
            back.click()
            expect(panel).to_contain_text("Device #3")
            old.click()
            expect(panel).to_contain_text("12 bytes")
            expect(panel).to_contain_text("History · no current MAC")
            expect(panel).not_to_contain_text("02:AB")
            card.locator(".device-link").filter(has_text="02:AB:00:00:00:02").click()
            expect(panel).to_contain_text("No usage history available for device #8.")
            expect(panel).not_to_contain_text("12 bytes")
            card.locator(".device-link").filter(has_text="02:AB:00:00:00:AA").click()
            expect(panel).to_contain_text("Device #" + str(big))
            expect(panel).to_contain_text(str(big+10) + " bytes")
            expect(panel).to_contain_text("Current MAC · 02:AB:00:00:00:AA")
            assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
            back.click()
            expect(panel).to_contain_text("Device #3")
            panel.get_by_label("Breakdown").select_option(label="Timeline")
            expect(panel).not_to_contain_text("Device #")
            expect(panel).to_contain_text(str(big+91) + " bytes")
            panel.get_by_label("Period", exact=True).select_option(label="Weekly")
            expect(more).to_be_visible()
            expect(plot.locator("g")).to_have_count(3)
            more.click()
            expect(plot.locator("g")).to_have_count(6)
            more.click()
            expect(plot.locator("g")).to_have_count(7)
            expect(more).to_be_hidden()
            expect(plot).to_have_attribute("aria-label", "Download and upload · full period")
            earlier.click()
            expect(plot.locator("g")).to_have_count(3)
            expect(panel.get_by_label("Range")).to_have_value("2 periods ago")
            panel.get_by_label("Period", exact=True).select_option(label="Yearly")
            expect(panel.get_by_label("Range")).to_have_value("Previous")
            expect(plot.locator("g")).to_have_count(3)
            assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
            assert not page.evaluate("document.cookie || localStorage.length || sessionStorage.length")
            assert requests.count(origin+"/api/login") == 1
            assert all(url.startswith(origin+"/") and "?" not in url for url in requests)
            pair_button.click()
            expect(dialog).to_contain_text("Comparison only")
            page.locator("#exit").evaluate("el => el.click()")
            expect(dialog).to_have_count(0)
            expect(page.locator("#login")).to_be_visible()
            assert not page.locator("article").count() and not page.context.cookies() and not errors
            assert requests.count(origin+"/api/pair-cancel") == 1
            assert requests.count(origin+"/api/pair-check") == 1
            print("PASS paired English 360px, exact totals, cancel, recheck and logout", "native" if native else "host")
            browser.close()
        print("PASS non-mutating payment previews and credit", "native" if native else "host")
        print("PASS billing history, credit, correction, reversal and session checks", "native" if native else "host")
        print("PASS range navigation, exact GB rounding and incremental traffic chart", "native" if native else "host")
        print("PASS current MAC, detached history, reassignment and direct links", "native" if native else "host")
        print("PASS device timelines, exact ID, scope isolation, paging and account return",
              "native" if native else "host")
        print("PASS native report HTTPS, C adapter and Chrome" if native else
              "PASS report HTTPS, origin, CSRF, no-store, one Chrome session, mobile paging, timeline and logout")
    finally:
        proc.terminate()
        assert proc.wait(timeout=10) == (-15 if native else 0)
