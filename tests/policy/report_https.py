"""Verified HTTPS over two isolated TAP links to the diskless ARM64 guest."""
import errno
import http.client
import json
import os
from pathlib import Path
import socket
import ssl
import subprocess
import sys
import time
import threading

assert os.geteuid() and os.getegid()
assert {name for _, name in socket.if_nameindex()} == {"lo", "tap1", "tap2"}
ip = "10.23.1.1"
mode_ip = "10.23.1.3"
root = Path("reports")
tls = ssl.create_default_context(cafile=str(root / "report-tls/server.crt"))
mode_tls = ssl.create_default_context(cafile=str(root / "mode-tls/server.crt"))
secret = (root / "report-secret").read_text().strip()
query = "devices,1,0,0,1,"


def wait_for(stage):
    until = time.monotonic() + (155 if stage=="EXPIRED" else 90)
    while time.monotonic() < until:
        log = Path("report.log").read_text(errors="replace")
        if "REPORT_STAGE_" + stage in log:
            return
        assert vm.poll() is None and "Kernel panic" not in log, stage
        time.sleep(.2)
    raise TimeoutError(stage)


def ack(stage):
    vm.stdin.write((stage + "\n").encode())
    vm.stdin.flush()


def isolation():
    # A routed ping proves that denial isn't simply a disconnected client.
    subprocess.run(["ping", "-I", "10.23.2.2", "-c", "2", "-W", "2", ip], check=True)
    for target in (ip, mode_ip, "10.23.2.1"):
        with socket.socket() as sock:
            sock.bind(("10.23.2.2", 0))
            sock.settimeout(2)
            result = sock.connect_ex((target, 8443))
            assert result in (errno.ECONNREFUSED, errno.EAGAIN, errno.ETIMEDOUT), result
    print("PASS customer denied on both guest addresses with routed control")


def request(path, body=None, auth=None, status=200, *, mode=False):
    host = mode_ip if mode else ip
    origin = "https://" + host + ":8443"
    conn = http.client.HTTPSConnection(host, 8443, context=mode_tls if mode else tls, timeout=15)
    headers = {"Origin": origin, "Content-Type": "application/octet-stream", **(auth or {})}
    try:
        conn.request("GET" if body is None else "POST", path, body, headers)
        response = conn.getresponse()
        raw = response.read()
        assert response.status == status, (path, status, response.status)
        kept = body is None and path in ("/app.js", "/style.css", "/theme.js")
        assert response.getheader("Cache-Control") == ("private, no-cache" if kept else "no-store"), path
        cookie = response.getheader("Set-Cookie", "")
        if status == 503 or path == "/api/logout" and status == 200:
            assert "Max-Age=0" in cookie
        elif status != 200:
            assert not cookie  # A refused old tab keeps the cookie of a newer sign-in.
        if status != 200:
            assert raw == b"{}"
        return (raw if body is None else json.loads(raw)), cookie
    finally:
        conn.close()


def login(mode=False):
    password = (root/"mode-secret").read_text().strip() if mode else secret
    data, cookie = request("/api/login", password, mode=mode)
    assert all(flag in cookie for flag in ("HttpOnly", "Secure", "SameSite=Strict"))
    return {"Cookie": cookie.split(";")[0], "X-Kahaf-CSRF": data["csrf"]}


def walk(auth):
    first, _ = request("/api/usage", query, auth)
    assert first["summary"]["total"] == "9007199254741084"
    assert request("/api/customers", "0", auth)[0]["id"] == "1"
    assert request("/api/devices", "1,0", auth)[0]["id"] == "1"
    assert request("/api/quote", "1,2,months,paid", auth)[0]["amount"] == "875"
    latest, _ = request("/api/billing", "1,0", auth)
    assert latest["revision"] == "4" and latest["credit"] == "125"
    assert request("/api/billing", "1,3", auth)[0]["amount"] == "750"
    token = first["next"]
    assert len(token) == 32
    second, _ = request("/api/usage", query + token, auth)
    assert [r["id"] for r in second["rows"]] == ["4", "5", "6"]
    assert len(second["next"]) == 32
    return second["next"]


def test():
    wait_for("BINDINGS")
    target = "2001:db8:1:0:ab:ff:fe00:1"
    for _ in range(150):
        rows = json.loads(subprocess.check_output(["ip","-j","addr","show","dev","tap2"]))[0]
        assert rows["address"] == "02:ab:00:00:00:01"
        addresses = {a["local"]:a for a in rows["addr_info"] if not a.get("tentative") and not a.get("dadfailed")}
        if "10.23.2.2" in addresses and target in addresses:
            assert 0 < addresses[target]["valid_life_time"] <= 300
            break
        time.sleep(.2)
    else:
        raise AssertionError(rows)
    assert "dev tap2" in subprocess.check_output(["ip","route","get",ip,"from","10.23.2.2"],text=True)
    link = socket.socket(socket.AF_INET6,socket.SOCK_DGRAM)
    link.bind((target,49172))
    seen = set()
    def answer():
        with link:
            while len(seen)<10:
                token, peer = link.recvfrom(64)
                assert peer[0]=="2001:db8:1::1", peer
                assert len(token)==16, len(token)
                assert token not in seen, len(seen)
                seen.add(token)
                link.sendto(token,peer)
    responder=threading.Thread(target=answer,daemon=True)
    responder.start()
    ack("BINDINGS")
    wait_for("BEFORE_MODE")
    for attempt in range(50):
        try:
            page, _ = request("/")
            break
        except ConnectionRefusedError:
            if attempt == 49:
                raise
            time.sleep(.2)
    assert b"Kahaf OS" in page
    for name in ("app.js", "style.css"):
        assert request("/" + name)[0] == (root / "report-ui" / name).read_bytes()
    isolation()
    # Keep the same authenticated report cursor across an unrelated worker crash.
    survivor = login()
    cursor = query + walk(survivor)
    ack("BEFORE_MODE")
    wait_for("MODE_DOWN")
    result, _ = request("/api/usage", cursor, survivor)
    assert not result["next"] and result["rows"][0]["id"] == "9007199254740993"
    bill, _ = request("/api/billing", "1,0", survivor)
    assert bill["revision"] == "4" and bill["credit"] == "125"
    request("/api/usage", query, status=403)
    ack("MODE_DOWN")
    wait_for("RENEW")
    assert len(seen)==5
    assert request("/api/billing", "1,0", survivor)[0] == bill
    assert os.write(9,b"renew\n")==6
    ack("RENEW")
    wait_for("LEASE_ACTIVE")
    assert len(seen)==6
    assert request("/api/billing", "1,0", survivor)[0] == bill
    stale_mode = login(mode=True)
    assert request("/api/mode","-",stale_mode,mode=True)[0] == {"revision":"2","mode":0}
    ack("LEASE_ACTIVE")
    wait_for("EXPIRED")
    assert len(seen)==7
    request("/api/mode","-",stale_mode,503,mode=True)
    assert request("/api/billing", "1,0", survivor)[0] == bill
    isolation()
    assert os.write(9,b"rebind\n")==7
    os.close(9)
    ack("EXPIRED")
    wait_for("CONTROLS")
    assert len(seen)==8
    assert "dev tap2" in subprocess.check_output(["ip","route","get",mode_ip,"from","10.23.2.2"],text=True)
    subprocess.run(["ping","-I","10.23.2.2","-c","2","-W","2",mode_ip],check=True)
    isolation()
    request("/api/mode","-",stale_mode,403,mode=True)
    request("/api/mode","-",survivor,403,mode=True)
    for name, asset in [("/", "index.html"),("/app.js","app.js"),("/style.css","style.css")]:
        assert request(name,mode=True)[0] == (root/"mode-ui"/asset).read_bytes()
    controls = login(mode=True)
    request("/api/billing","1,0",controls,403)
    assert request("/api/mode","-",controls,mode=True)[0] == {"mode":0,"revision":"2"}
    for revision, target_mode in [(2,1),(3,0)]:
        body = f"{revision},{target_mode}"
        assert request("/api/change",body,controls,mode=True)[0] == {}
        assert request("/api/change",body,controls,mode=True)[0] == {"result":"stale"}
        assert request("/api/mode","-",controls,mode=True)[0] == {"mode":target_mode,"revision":str(revision+1)}
        assert request("/api/billing","1,0",survivor)[0] == bill
    request("/api/logout","-",controls,mode=True)
    request("/api/mode","-",controls,403,mode=True)
    ack("CONTROLS")
    wait_for("READY")
    responder.join(timeout=2)
    assert len(seen)==10 and not responder.is_alive()
    assert request("/api/billing", "1,0", survivor)[0] == bill
    assert request("/api/customers", "0", survivor)[0]["id"] == "1"
    request("/api/logout", "-", survivor)
    request("/api/billing", "1,0", survivor, 403)
    isolation()
    print("PASS management cursor and billing session across guarded mode worker crash")
    request("/api/usage", query, status=403)
    auth = login()
    request("/api/usage", query, {**auth, "X-Kahaf-CSRF": "0" * 64}, 403)
    request("/api/billing", "1,0", {**auth, "X-Kahaf-CSRF": "0" * 64}, 403)
    pending = query + walk(auth)
    ack("READY")
    wait_for("DOWN")
    request("/api/usage", pending, auth, 503)
    request("/api/billing", "1,0", auth, 503)
    ack("DOWN")
    wait_for("RESTORED")
    request("/api/usage", pending, auth, 403)
    request("/api/billing", "1,0", auth, 403)
    fresh = login()
    request("/api/usage", pending, fresh, 400)
    last = query + walk(fresh)
    data, _ = request("/api/usage", last, fresh)
    assert not data["next"] and data["rows"][0]["id"] == "9007199254740993"
    request("/api/usage", last, fresh, 400)
    chart, _ = request("/api/usage", "chart,1,9007199254740993,0,1,", fresh)
    assert chart["summary"]["up"] == "9007199254740993"
    isolation()
    request("/api/logout", "-", fresh)
    request("/api/usage", query, fresh, 403)
    request("/api/billing", "1,0", fresh, 403)
    print("PASS guest billing, report continuity, CSRF, restart and logout")
    ack("RESTORED")
    wait_for("STOPPED")
    with socket.socket() as sock:
        sock.settimeout(3)
        assert sock.connect_ex((ip, 8443)) == errno.ECONNREFUSED
    with socket.socket() as sock:
        sock.settimeout(3)
        assert sock.connect_ex((mode_ip, 8443)) == errno.ECONNREFUSED
    ack("STOPPED")
    assert vm.wait(timeout=20) == 0
    print("PASS OpenWrt report HTTPS, shared login, worker outage, stale cursor and logout")


with open("report.log", "wb") as log:
    vm = subprocess.Popen(sys.argv[1:], stdin=subprocess.PIPE, stdout=log, stderr=log)
    try:
        test()
    finally:
        if vm.poll() is None:
            vm.kill()
            vm.wait()
