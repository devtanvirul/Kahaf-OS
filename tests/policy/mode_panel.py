"""Dedicated loopback listener, real mode worker, temporary private store."""
from pathlib import Path
import http.client
import json
import os
import secrets
import shutil
import ssl
import subprocess
import sys
import time
from urllib.parse import urlsplit
from playwright.sync_api import sync_playwright, expect

assert os.geteuid() and os.getegid()
root = Path(sys.argv[1])
state = root / "state"
runtime = root / "run"
password = secrets.token_hex(24)
subprocess.run([root/"worker",state,"init"],input=password.encode(),check=True)
tls = ssl.create_default_context(cafile=str(root/"server.crt"))


def start():
    child = subprocess.Popen([root/"worker",state,runtime])
    for _ in range(200):
        assert child.poll() is None, (child.returncode,list(state.iterdir()),list(runtime.iterdir()))
        if (runtime/"control.sock").exists():
            return child
        time.sleep(.025)
    child.kill()
    child.wait()
    raise AssertionError("Worker startup timeout")


def post(route, body, status, auth=None):
    conn = http.client.HTTPSConnection("127.0.0.1",urlsplit(origin).port,context=tls,timeout=10)
    try:
        headers = {"Origin":origin,"Content-Type":"application/octet-stream",**(auth or {})}
        conn.request("POST","/api/"+route,body,headers)
        res = conn.getresponse()
        raw = res.read()
        assert res.status == status, (route,status,res.status)
        assert res.getheader("Cache-Control") == "no-store"
        return json.loads(raw or b"{}"), res.getheader("Set-Cookie","")
    finally:
        conn.close()


worker = start()
panel = subprocess.Popen([root/"panel","lo","-","127.0.0.1"],stdout=subprocess.PIPE,text=True)
try:
    origin = panel.stdout.readline().strip()
    assert origin.startswith("https://127.0.0.1:")
    post("mode","-",403)
    post("login",password+"!",403)
    post("login",password,400,{"Origin":"https://example.invalid"})
    post("customers","0",400)
    data, cookie = post("login",password,200)
    assert all(x in cookie for x in ("__Host-kahaf-mode=","Secure","HttpOnly","SameSite=Strict"))
    auth = {"Cookie":cookie.split(";")[0],"X-Kahaf-CSRF":data["csrf"]}
    post("change","0,1",403,{**auth,"X-Kahaf-CSRF":"0"*64})
    for body in ("01,1","-1,1","9223372036854775808,1","0,2","0,1,1","0,1\x00"):
        post("change",body,400,auth)
    assert post("change","1,1",200,auth)[0] == {"result":"stale"}
    assert post("mode","-",200,auth)[0] == {"revision":"0","mode":0}
    post("logout","-",200,auth)
    post("mode","-",403,auth)
    with sync_playwright() as pw:
        browser = pw.chromium.launch(executable_path=shutil.which("google-chrome") or shutil.which("chromium"))
        page = browser.new_page(ignore_https_errors=True,viewport={"width":360,"height":740})
        page.set_default_timeout(8000)
        page.goto(origin)
        def sign_in():
            page.fill("#secret",password)
            page.click("#login button")
            expect(page.locator("#controls")).to_be_visible()
        def switch():
            page.click("#switch")
            page.click("#apply")
        sign_in()
        expect(page.locator("#revision")).to_have_text("Revision 0")
        page.click("#switch")
        page.click("#cancel")
        assert not (state/"held").exists()
        (state/"fail-once").touch()
        switch()
        expect(page.locator("#status")).to_contain_text("Previous mode restored")
        expect(page.locator("#revision")).to_have_text("Revision 0")
        switch()
        expect(page.locator("#revision")).to_have_text("Revision 1")
        expect(page.locator("#current")).to_have_text("Saved mode: OpenWrt")
        assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
        worker.terminate()
        assert worker.wait(timeout=8)==0
        worker = start()
        switch()
        expect(page.locator("#status")).to_contain_text("Access denied")
        sign_in()
        expect(page.locator("#revision")).to_have_text("Revision 1")
        switch()
        expect(page.locator("#current")).to_have_text("Saved mode: Kahaf")
        expect(page.locator("#revision")).to_have_text("Revision 2")
        page.click("#logout")
        expect(page.locator("#status")).to_have_text("Signed out.")
        browser.close()
    print("PASS mode HTTPS, CSRF, stale revision, mobile rollback, restart and sign-out")
finally:
    for child in (panel,worker):
        if child.poll() is None:
            child.terminate()
            child.wait(timeout=8)
