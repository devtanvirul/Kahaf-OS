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
        first, _ = request(200, headers=auth)
        assert first["summary"]["total"] == str(big+91)
        assert request(200, {"after": "0"}, auth, "customers")[0]["id"] == "1"
        token = dict(query, next=first["next"])
        request(200, token, auth)
        request(400, token, auth)
        request(200, {}, auth, "logout")
        request(403, headers=auth)

        with sync_playwright() as pw:
            browser = pw.chromium.launch(executable_path=shutil.which("google-chrome") or shutil.which("chromium"))
            page = browser.new_page(ignore_https_errors=True, viewport={"width": 360, "height": 780})
            requests, errors = [], []
            page.on("request", lambda r: requests.append(r.url))
            page.on("pageerror", lambda err: errors.append(str(err)))
            page.goto(origin)
            page.locator("#password").fill(secret.decode())
            page.get_by_role("button", name="Sign in").click()
            expect(page.locator("article")).to_have_count(2)
            card = page.locator("article").first
            card.get_by_role("button", name="Data usage").click()
            panel = card.locator(".usage")
            expect(panel).to_contain_text(str(big+91) + " bytes")
            card.get_by_role("button", name="Devices · 7 / 8").click()
            expect(card.locator("code")).to_have_count(7)
            expect(panel).to_contain_text("Current MAC · 02:AB:00:00:00:01")
            old = panel.get_by_role("button", name="View timeline for device #2", exact=True)
            expect(old.locator("..")).to_contain_text("History · no current MAC")
            expect(old.locator("..")).not_to_contain_text("02:AB")
            more = panel.get_by_role("button", name="Next page")
            more.click()
            expect(panel).to_contain_text("Device #6")
            more.click()
            expect(panel).to_contain_text("Device #" + str(big))
            expect(more).to_be_hidden()
            assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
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
            page.locator("#exit").click()
            expect(page.locator("#login")).to_be_visible()
            assert not page.locator("article").count() and not page.context.cookies() and not errors
            browser.close()
        print("PASS range navigation, exact GB rounding and incremental traffic chart", "native" if native else "host")
        print("PASS current MAC, detached history, reassignment and direct links", "native" if native else "host")
        print("PASS device timelines, exact ID, scope isolation, paging and account return",
              "native" if native else "host")
        print("PASS native report HTTPS, C adapter and Chrome" if native else
              "PASS report HTTPS, origin, CSRF, no-store, one Chrome session, mobile paging, timeline and logout")
    finally:
        proc.terminate()
        assert proc.wait(timeout=10) == (-15 if native else 0)
