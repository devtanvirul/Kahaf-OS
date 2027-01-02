"""Customer portal on a real bridge with separate stations.

Runs as root in an empty network namespace. Services and Chrome run as the
unprivileged caller. Neighbour entries come from the kernel. Lease files,
customers and passwords are synthetic and removed afterwards.
"""
import json
import os
from pathlib import Path
import re
import secrets
import socket
import subprocess
import sys
import threading
import time
from urllib.parse import quote

ADDRESS, PORT = "10.23.2.1", 8080
HOST = f"{ADDRESS}:{PORT}"
ORIGIN = "http://" + HOST
PROBE = b"GET /generate_204 HTTP/1.1\r\nHost: example.net\r\n\r\n"
NAMES = {1: "গ্রাহক &lt;এক&gt;", 2: "গ্রাহক দুই", 3: "গ্রাহক তিন", 4: "গ্রাহক চার"}
STRANGER, LATER, NONE, OLD = ("দেখানোর মতো তথ্য নেই", "একটু পরে আবার চেষ্টা করুন",
                               "ইন্টারনেট চালু আছে", "পাতাটি পুরোনো হয়ে গেছে")
DUE = "বিল পরিশোধের সময় হয়েছে"
OVER = "ইন্টারনেট চালু আছে, এই পাতাটি বন্ধ করতে পারেন।"
START, BLOCKED = "আপনার ইন্টারনেট এখনও সচল হয়নি", "সংযোগ বন্ধ আছে"

LOOK = {"/look/" + f.name: f.read_bytes() for f in (Path(__file__).parents[2] / "host/look").glob("*.w*")}

if sys.argv[1] == "browse":  # Child in a customer station.
    from playwright.sync_api import sync_playwright, expect
    import shutil
    who, shots = sys.argv[2], sys.argv[3]
    with sync_playwright() as pw:
        chrome = pw.chromium.launch(executable_path=shutil.which("google-chrome"), chromium_sandbox=False,
                                    args=["--no-proxy-server"])
        page = chrome.new_page(viewport={"width": 360, "height": 740})
        page.set_default_timeout(10000)
        expect.set_options(timeout=10000)
        asked, broken = [], []
        page.on("request", lambda r: asked.append(r.url))
        page.on("pageerror", lambda e: broken.append(str(e)))
        reply = page.goto(ORIGIN + "/")
        assert page.evaluate("document.documentElement.lang") == "bn"
        page.screenshot(path=f"{shots}/{who}.png")
        heading = page.get_by_role("heading")
        if who == "grace":
            assert reply.status == 200
            expect(heading).to_have_text("বিল পরিশোধের সময় হয়েছে")
            expect(page.locator("main")).to_contain_text("গ্রাহক চার")
            expect(page.locator("strong")).to_have_text("৳521")
            expect(page.locator("h1 + p")).to_contain_text("প্রিয় গ্রাহক চার, আপনার বিল পরিশোধের তারিখ ছিল ")
            expect(page.locator("h1 + p")).to_contain_text("। ১ দিন পার হয়ে গেছে। সংযোগ চালু রাখতে আগামী ৪ দিনের মধ্যে ৳521 পরিশোধ করুন।")
            assert page.locator("[role=timer] i").evaluate("e => e.getAnimations()[0].effect.getTiming().duration") == 9000
            assert page.locator("[role=timer] u").evaluate("e => e.getBoundingClientRect().height") < 30  # One number at a time.
            page.set_viewport_size({"width": 320, "height": 568})
            assert page.evaluate("document.documentElement.scrollWidth<=innerWidth")
            page.set_viewport_size({"width": 360, "height": 740})
            page.get_by_role("button", name="বুঝেছি").click()
            expect(heading).to_have_text(OVER)
            assert page.url == ORIGIN + "/done"
            page.screenshot(path=f"{shots}/done.png")
            # The details stay as long as somebody reads them.
            page.get_by_role("link", name="বিলের তথ্য দেখুন").click()
            expect(page.locator("details p")).to_be_visible()
            page.get_by_role("link", name="বুঝেছি").click()
            expect(heading).to_have_text(OVER)
            # The next connection. Nobody touches the page.
            page.goto(ORIGIN + "/")
            expect(heading).to_have_text("বিল পরিশোধের সময় হয়েছে")
            begin = time.monotonic()
            expect(heading).to_have_text(OVER, timeout=15000)
            assert 8 < time.monotonic() - begin < 13
        elif who == "expired":
            expect(heading).to_have_text("ইন্টারনেটের মেয়াদ শেষ")
            expect(page.locator("form")).to_have_count(0)
            print("shown", flush=True)
            expect(heading).to_have_text(NONE)  # The admin records a payment, nobody touches the page.
        elif who == "new":
            assert reply.status == 403
            expect(heading).to_have_text(START)
            expect(page.locator(".state")).to_be_visible()
            expect(page.locator("strong")).to_have_text("+৮৮০ ১৭০০ ০০০০০০")
            assert page.get_by_role("link", name="কল করুন").get_attribute("href") == "tel:+8801700000000"
            box = page.locator("div")
            expect(box.locator("code")).to_have_text(sys.argv[4])
            expect(box.locator("b")).to_have_text("Private MAC")
            # Order, one line and a narrow phone.
            assert page.evaluate("[...document.querySelectorAll('main > *, article > *')].map(e => e.tagName).join()") == \
                "HEADER,ARTICLE,H1,P,HR,DIV,SECTION,A,A,FOOTER"
            page.set_viewport_size({"width": 320, "height": 568})
            assert page.evaluate("document.documentElement.scrollWidth<=innerWidth")
            assert box.locator("code").evaluate("e => e.scrollWidth<=e.clientWidth && e.getClientRects()[0].height<32")
            page.screenshot(path=f"{shots}/{who}-320.png")
            page.get_by_role("link", name="আবার দেখুন").click()
            expect(heading).to_have_text(START)
            print("shown", flush=True)
            expect(heading).to_have_text(NONE)  # The admin registers the device, nobody touches the page.
        elif who == "guest":
            assert reply.status == 403
            expect(heading).to_have_text(START)
            expect(page.locator("form")).to_have_count(0)
            page.get_by_role("link", name="আপনি কি গেস্ট?").click()
            field = page.get_by_label("আপনার গেস্ট কোডটি লিখুন")
            expect(field).to_be_in_viewport()
            page.screenshot(path=f"{shots}/guest-form.png", full_page=True)
            page.set_viewport_size({"width": 320, "height": 568})
            assert page.evaluate("document.documentElement.scrollWidth<=innerWidth")
            page.set_viewport_size({"width": 360, "height": 740})
            # The page of a new device opens itself again. This one must leave what is typed.
            field.press_sequentially("zz")
            page.wait_for_timeout(5000)
            expect(field).to_have_value("zz")
            field.fill("ZZZZ")
            page.get_by_role("button", name="কোড দিয়ে চালু করুন").click()
            expect(page.get_by_role("alert")).to_have_text("কোডটি মেলেনি। আবার দেখে লিখুন।")
            page.screenshot(path=f"{shots}/guest-wrong.png", full_page=True)
            field.fill("k7m-4pq")
            field.press("Enter")
            expect(heading).to_have_text("স্বাগতম! ইন্টারনেট চালু হয়েছে")
            assert page.url.split("#")[0] == ORIGIN + "/welcome"
            expect(page.locator("main")).to_contain_text("মেহমান ঘর")
            page.goto(ORIGIN + "/")
            expect(heading).to_have_text(NONE)
        elif who == "pays":
            expect(heading).to_have_text("ইন্টারনেটের মেয়াদ শেষ")
            box = page.locator("svg.qr").bounding_box()
            assert box["width"] > 220 and abs(box["width"] - box["height"]) < 1, box
            assert page.locator("body").inner_text().count("Kahaf") == 0
            page.screenshot(path=f"{shots}/qr.png", full_page=True)
            page.get_by_role("link", name="টাকা পাঠিয়েছি").click()
            page.get_by_label("আপনার নাম").fill("রহিম")
            page.get_by_label("কত টাকা পাঠিয়েছেন").fill("পাঁচশ")
            page.get_by_label("যে নম্বর থেকে পাঠিয়েছেন, তার শেষ ৪টি সংখ্যা").fill("০১৭১১-২৩৪৮২১")
            page.set_viewport_size({"width": 320, "height": 568})
            assert page.evaluate("document.documentElement.scrollWidth<=innerWidth")
            page.set_viewport_size({"width": 360, "height": 740})
            page.get_by_role("button", name="জমা দিন").click()
            expect(page.get_by_role("alert")).to_contain_text("শুধু সংখ্যায় লিখুন")
            expect(page.get_by_label("আপনার নাম")).to_have_value("রহিম")
            page.screenshot(path=f"{shots}/tell.png", full_page=True)
            page.get_by_label("কত টাকা পাঠিয়েছেন").fill("৫০২")
            page.get_by_role("button", name="জমা দিন").click()
            expect(heading).to_have_text("ধন্যবাদ, আমরা জেনেছি")
            assert page.url == ORIGIN + "/sent"
            expect(page.locator("main")).to_contain_text("4821")
            page.screenshot(path=f"{shots}/sent.png", full_page=True)
            print("shown", flush=True)
            expect(heading).to_have_text("বিল পরিশোধ হয়েছে")  # The owner confirms, nobody touches the page.
            page.screenshot(path=f"{shots}/found.png", full_page=True)
        else:
            status, text = {"unknown": (403, STRANGER), "free": (200, NONE), "later": (503, LATER)}[who]
            assert reply.status == status
            expect(heading).to_have_text(text)
            # A working connection needs no way back to this page.
            expect(page.get_by_role("link", name="আবার খুলুন")).to_have_count(0 if who == "free" else 1)
            page.reload() if who == "free" else page.get_by_role("link", name="আবার খুলুন").click()
            expect(heading).to_have_text(text)
        assert page.evaluate("document.documentElement.scrollWidth<=innerWidth")
        expect(page.get_by_role("link", name="devtanvirul.com")).to_have_attribute("href", "https://devtanvirul.com/")
        assert page.locator("script,img,iframe").count() == 0 and not page.context.cookies()
        assert {u.split("#")[0] for u in asked} <= {ORIGIN + path for path in ("/", "/ack", "/done", "/bill", "/guest", "/welcome", "/paid", "/sent", "/favicon.ico")} | {ORIGIN + path for path in LOOK}, asked
        assert not broken, broken
        chrome.close()
    sys.exit()

if sys.argv[1] == "phone":  # Child in a customer station. The sign-in window of a phone, by its documentation.
    from playwright.sync_api import sync_playwright, expect
    import http.client
    import shutil
    check, sites = sys.argv[2], sys.argv[4:]

    def ask(host, path, method="GET"):
        c = http.client.HTTPConnection(host, timeout=5)
        c.request(method, path)
        r = c.getresponse()
        return r.status, r.getheader("Location"), r.read()

    # What the phone does right after it has an address.
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1)
    s.bind(("0.0.0.0", 68))
    s.sendto(bytes(300), ("255.255.255.255", 67))
    s.close()
    assert ask(sites[0], check) == (302, ORIGIN + "/", b"")
    # An app beside it. The same request again reaches its server, also with a body.
    assert ask(sites[1], "/feed?a=1", "POST") == (307, f"http://{sites[1]}/feed?a=1", b"")
    assert ask(sites[1], "/feed?a=1", "POST") == (200, None, b"POST /feed?a=1")
    assert ask(sites[0], check)[0] == 302
    # Phones soon use a source port again. The answer still comes from the address of the new connection.
    port = 0
    for site, path in ((sites[0], check), (sites[2], "/again"), (sites[0], check)):
        with socket.socket() as s:
            s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
            s.bind(("0.0.0.0", port))
            port = s.getsockname()[1]
            s.settimeout(8)
            s.connect((site, 80))
            s.sendall(f"GET {path} HTTP/1.1\r\nHost: {site}\r\n\r\n".encode())
            assert s.recv(64).startswith(b"HTTP/1." if path == "/again" else b"HTTP/1.1 302"), site
    # The portal may still wait out the last connection of a source port, and the kernel then answers a new one
    # with the mark of the old answer. That says nothing about the new address: the check still gets the page.
    # How the kernel takes such a connection is random, so there are several. Nobody lives at these addresses.
    begin = 20 * int(sites[1].rsplit(".", 1)[1])  # Others for each time it joins: it may reach the last ones directly.
    for last in range(begin, begin + 20):
        port = 0
        for site, path, want in ((f"192.0.2.{last}", "/app", b"307"), (sites[0], check, b"302")):
            with socket.socket() as s:
                s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
                s.bind(("0.0.0.0", port))
                port = s.getsockname()[1]
                s.settimeout(8)
                s.connect((site, 80))
                s.sendall(f"GET {path} HTTP/1.1\r\nHost: {site}\r\n\r\n".encode())
                first = s.recv(1000)
                assert first.split()[1:2] == [want], (last, site, first)
                assert s.recv(1000) == b""  # Closed by the portal first, so the portal is the one that waits.
    with sync_playwright() as pw:
        chrome = pw.chromium.launch(executable_path=shutil.which("google-chrome"), chromium_sandbox=False,
                                    args=["--no-proxy-server"])
        page = chrome.new_page(viewport={"width": 360, "height": 740})
        page.goto(f"http://{sites[0]}{check}")
        heading = page.get_by_role("heading")
        expect(heading).to_have_text("বিল পরিশোধের সময় হয়েছে")
        assert page.url == ORIGIN + "/" and ask(sites[0], check)[0] == 302
        if sys.argv[3] == "press":
            button = page.get_by_role("button", name="বুঝেছি")  # The first time it is also recorded.
            button.or_(page.get_by_role("link", name="বুঝেছি")).click()
        expect(heading).to_have_text(OVER, timeout=15000)
        # Now the check succeeds, so that the phone can close its window.
        assert ask(sites[0], check) == (204, None, b"")
        # Also from a source port that was led to the page a moment ago.
        with socket.socket() as s:
            s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
            s.bind(("0.0.0.0", port))
            s.settimeout(8)
            s.connect((sites[0], 80))
            s.sendall(f"GET {check} HTTP/1.1\r\nHost: {sites[0]}\r\n\r\n".encode())
            first = s.recv(64)
            assert first.split()[1:2] == [b"204"], first
        chrome.close()
    sys.exit()

if sys.argv[1] == "behind":  # Child behind another router that has a name server of its own.
    import http.client
    from urllib.parse import urlsplit

    def resolve(name, server):
        ask = b"\x12\x34\x01\x00\x00\x01" + bytes(6)
        ask += b"".join(bytes([len(part)]) + part.encode() for part in name.split(".")) + b"\0\0\x01\0\x01"
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
            s.settimeout(2)
            s.connect((server, 53))  # Only an answer from this very server counts.
            s.send(ask)
            return socket.inet_ntoa(s.recv(512)[-4:])

    def fetch(url, method="GET"):
        parts = urlsplit(url)
        c = http.client.HTTPConnection(resolve(parts.hostname, sys.argv[2]) if parts.hostname[-1].isalpha() else parts.netloc,
                                       timeout=5)
        c.request(method, parts.path, headers={"Host": parts.netloc})
        r = c.getresponse()
        return r.status, r.getheader("Location"), r.read().decode()

    try:
        for method in ("HEAD", "GET"):
            status, to, body = fetch("http://connectivitycheck.gstatic.com/generate_204", method)
            assert status == 204 or (status, to) == (302, ORIGIN + "/"), (method, status, to)
        print("online" if status == 204 else re.search("<h1>(.*?)</h1>", fetch(to)[2])[1])
    except TimeoutError:
        print("nothing")
    sys.exit()

if sys.argv[1] == "http":  # Child in a customer station. One JSON line per request.
    for line in sys.stdin:
        raw = bytes.fromhex(line)
        try:
            with socket.create_connection((ADDRESS, PORT), timeout=8) as s:
                s.sendall(raw)
                data = b""
                while chunk := s.recv(65536):
                    data += chunk
            print(data.hex(), flush=True)
        except OSError:
            print("", flush=True)
    sys.exit()

if sys.argv[1] == "slow":  # Child in a customer station.
    held = []
    for i in range(10):
        s = socket.create_connection((ADDRESS, PORT), timeout=3)
        s.settimeout(12)
        s.sendall(b"GET / HTTP/1.1\r\nX: ")
        held.append(s)
    print("held", flush=True)
    begin = time.monotonic()
    open_ = set(held)
    while open_ and time.monotonic() - begin < 11:
        for s in list(open_):
            try:
                s.sendall(b"a")
                s.setblocking(False)
                if s.recv(100) == b"":
                    open_.discard(s)
            except BlockingIOError:
                pass
            except OSError:
                open_.discard(s)
        time.sleep(.2)
    print(len(open_), time.monotonic() - begin, flush=True)
    sys.exit()

if sys.argv[1] == "idle":  # Child in a customer station. COUNT connections from each ADDRESS that say nothing.
    held = [socket.create_connection((ADDRESS, PORT), timeout=3, source_address=(address, 0))
            for address in sys.argv[3:] for _ in range(int(sys.argv[2]))]
    print("held", flush=True)
    sys.stdin.readline()
    held[0].sendall(PROBE)
    print(held[0].recv(12), flush=True)
    sys.exit()

build, uid, gid = Path(sys.argv[1]), int(sys.argv[2]), int(sys.argv[3])
if socket.if_nameindex() != [(1, "lo")] or os.readlink("/proc/self/ns/net") == sys.argv[4]:
    raise RuntimeError("Expected an empty disposable network namespace")
uid, gid = uid or 41873, gid or 41873  # An unprivileged number that is not the one of kahaf-policy.
lab, home = build / "lab", build / "home"
os.chown(lab, uid, gid)
home.mkdir()
os.chown(home, uid, gid)
env = {**os.environ, "HOME": str(home), "TZ": "BDT-6", "ASAN_OPTIONS": "detect_leaks=1"}
user = dict(user=uid, group=gid, extra_groups=[], env=env)
state, runtime, db = lab / "state", lab / "run", lab / "state/billing.db"
leases, mark = build / "dhcp.leases", build / "clock"
password = secrets.token_hex(16).encode()
processes = []


def ip(*args, ns=None):
    enter = ["nsenter", "-t", str(ns.pid), "-n"] if ns else []
    subprocess.run([*enter, "ip", *args], check=True, timeout=5)


def spawn(*args, **kw):
    p = subprocess.Popen(args, **kw)
    processes.append(p)
    return p


class Station:
    """One device on the customer bridge with its own link address."""
    def __init__(self, n, mac=None):
        self.n, self.address, self.mac = n, f"10.23.2.{10+n}", mac or f"02:ab:00:00:00:0{n}"
        self.ns = spawn("unshare", "--net", "sh", "-c", "echo ready; exec sleep 600", stdout=subprocess.PIPE)
        assert self.ns.stdout.readline() == b"ready\n"
        ip("link", "add", f"port{n}", "type", "veth", "peer", "name", "uplink", "netns", str(self.ns.pid))
        ip("link", "set", f"port{n}", "master", "customer", "up")
        ip("link", "set", "uplink", "address", self.mac, "up", ns=self.ns)
        ip("addr", "add", f"{self.address}/24", "dev", "uplink", ns=self.ns)
        self.http = self.child("http", stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
        self.lock = threading.Lock()

    def child(self, *args, **kw):
        return spawn("nsenter", "-t", str(self.ns.pid), "-n", "setpriv", f"--reuid={uid}", f"--regid={gid}",
                     "--clear-groups", sys.executable, __file__, *args, env=env, **kw)

    def raw(self, data):
        with self.lock:
            self.http.stdin.write(data.hex()+"\n")
            self.http.stdin.flush()
            reply = bytes.fromhex(self.http.stdout.readline())
        if not reply:
            return None, ""
        head, body = reply.split(b"\r\n\r\n", 1)
        head = head.decode()
        assert f"Content-Length: {len(body)}\r\n" in head
        if head.startswith("HTTP/1.1 307 "):  # The answer in place of another site, without a page.
            self.head = head
            return 307, body.decode()
        for line in ("Cache-Control: no-store", "X-Frame-Options: DENY", "X-Content-Type-Options: nosniff",
                     "frame-ancestors 'none'", "Connection: close"):
            assert line in head
        assert "Set-Cookie" not in head and b"http://" not in body
        # One link in the last line, and nothing that a page would load.
        assert b"https://" not in body.replace(b'<a href="https://devtanvirul.com/"', b"", 1)
        self.head = head
        self.again = (re.findall(r"\r\nRefresh: ([^\r]*)", head) or [None])[0]
        return int(head.split()[1]), body.decode()

    def picture(self, path, host=HOST):
        with self.lock:
            self.http.stdin.write(f"GET {path} HTTP/1.1\r\nHost: {host}\r\n\r\n".encode().hex()+"\n")
            self.http.stdin.flush()
            return bytes.fromhex(self.http.stdout.readline())

    def get(self, extra="", host=HOST, path="/"):
        return self.raw(f"GET {path} HTTP/1.1\r\nHost: {host}\r\n{extra}\r\n".encode())

    def ack(self, token, origin=ORIGIN, extra=""):
        return self.raw((f"POST /ack HTTP/1.1\r\nHost: {HOST}\r\n" + (f"Origin: {origin}\r\n" if origin else "") +
                         f"Content-Type: application/x-www-form-urlencoded\r\nContent-Length: 38\r\n{extra}\r\n"
                         f"token={token}").encode())

    def join(self, code, origin=ORIGIN):
        body = "code=" + quote(code)
        return self.raw((f"POST /guest HTTP/1.1\r\nHost: {HOST}\r\n" + (f"Origin: {origin}\r\n" if origin else "") +
                         f"Content-Type: application/x-www-form-urlencoded\r\nContent-Length: {len(body)}\r\n\r\n{body}").encode())

    def tell(self, name="রহিম", amount="৫০২", last="4821", origin=ORIGIN, body=None, more=""):
        body = body or f"name={quote(name)}&amount={quote(amount)}&last={quote(last)}{more}"
        return self.raw((f"POST /paid HTTP/1.1\r\nHost: {HOST}\r\n" + (f"Origin: {origin}\r\n" if origin else "") +
                         f"Content-Type: application/x-www-form-urlencoded\r\nContent-Length: {len(body)}\r\n\r\n{body}").encode())

    def went(self, reply, path):
        return reply == (303, "") and f"\r\nLocation: {path}\r\n" in self.head + "\r\n"

    def notice(self):
        """Own notice only. Returns the page token, if one is offered."""
        status, body = self.get()
        assert status == 200 and NAMES[self.n] in body, (status, body)
        assert not any(name in body for n, name in NAMES.items() if n != self.n)
        assert "0123456789" not in body  # Phone display is off by default.
        found = re.search(r'name=token value=([0-9a-f]{32})>', body)
        return found and found[1]

    def browse(self, who, then=None):
        p = self.child("browse", who, str(home), self.mac.upper(), stdout=subprocess.PIPE if then else None)
        if then:
            assert p.stdout.readline() == b"shown\n"
            then()
        assert p.wait(timeout=60) == 0, who


def neutral(reply, status, text, own=None):
    assert reply[0] == status and f"<h1>{text}</h1>" in reply[1], reply
    # Its own name at most, on the pages for a working and for a blocked connection.
    assert own is None or NAMES[own] in reply[1]
    assert not any(name in reply[1] for n, name in NAMES.items() if n != own) and "৳" not in reply[1] and "token" not in reply[1]


def write_leases(rows):
    temporary = build / "leases-new"
    temporary.write_text("".join(f"{expiry} {mac} {address} * *\n" for expiry, mac, address in rows))
    temporary.chmod(0o644)
    temporary.rename(leases)


def usual(ttl=3600, skip=()):
    # Another network in the same file, as on a router with two DHCP pools.
    write_leases([(int(time.time())+ttl, "02:cd:00:00:00:77", "10.23.1.2")] +
                 [(int(time.time())+ttl, s.mac, s.address) for s in [*stations, unknown] if s not in skip])


def command(*args, program="portal", **kw):
    return subprocess.run([build / program, *args], timeout=20, **{**user, **kw}).returncode


def args(interface="customer", other="management", address=ADDRESS, port=PORT, file=leases, store=state):
    return [interface, other, address, str(port), str(file), str(store)]


def portal(program="portal-sanitized"):
    p = spawn(build / program, *args(), **user)
    for _ in range(100):
        assert p.poll() is None, program
        if subprocess.run(["ss", "-Hltn", f"sport = :{PORT}"], capture_output=True).stdout:
            return p
        time.sleep(.05)
    raise AssertionError("portal not listening")


def stop(p):
    p.terminate()
    assert p.wait(timeout=10) == 0, p.returncode


def ask(frame, size):
    code = ("import socket,sys\ns=socket.socket(socket.AF_UNIX,socket.SOCK_SEQPACKET)\ns.settimeout(15)\n"
            "s.connect(sys.argv[1])\ns.sendall(bytes.fromhex(sys.stdin.read()))\nprint(s.recv(4096).hex())")
    out = subprocess.run([sys.executable, "-c", code, runtime / "control.sock"], input=frame.hex().encode(),
                         capture_output=True, timeout=25, **user)
    data = bytes.fromhex(out.stdout.decode()) if not out.returncode else b"\xff"
    return data[0], data[1:1+size]


class Admin:
    """The real writer over its private socket."""
    def __init__(self):
        self.process = spawn(build / "billing", "service", state, runtime, **user)
        for _ in range(200):
            assert self.process.poll() is None
            if ask(b"\x01\x03"+bytes(72), 0)[0] == 2:
                break
            time.sleep(.05)
        self.login()

    def login(self):
        rc, self.ticket = ask(b"\x01\x01"+password, 64)
        assert not rc

    def op(self, n, body, size=0):
        return ask(bytes([1, n]) + self.ticket + body, size)

    def texts(self, change):
        """Read the saved portal texts and save them again after a change."""
        rc, data = self.op(22, bytes(10), 210)
        total, raw = int.from_bytes(data[8:10], "big"), data[10:]
        assert not rc
        while len(raw) < total:
            rc, data = self.op(22, data[:8] + len(raw).to_bytes(2, "big"), 210)
            assert not rc
            raw += data[10:]
        revision, payload = data[:8], change(raw[:total].decode()).encode()
        token = bytes(16)
        for i in range(0, len(payload), 100):
            rc, token = self.op(23, revision + i.to_bytes(2, "big") + bytes([i+100 >= len(payload)]) + token +
                                payload[i:i+100], 16)
            if rc:
                return rc
        return self.op(24, token)[0]

    def review(self):
        rc, data = self.op(26, b"\x01", 200)
        assert not rc
        return data[:16]

    def code(self, owner, text):
        """1 saved, 2 another customer has it, 3 not free or gone. A refused request gives its status, negative."""
        rc, data = self.op(79, owner.to_bytes(8, "big") + text.encode().ljust(6, b"\0"), 1)
        return -rc if rc else data[0]

    def codes(self, after=0):
        rc, data = self.op(78, after.to_bytes(8, "big"), 100)
        assert not rc and not data[1]
        rows = [data[2+14*i:16+14*i] for i in range(data[0])]
        return {int.from_bytes(row[:8], "big"): row[8:].rstrip(b"\0").decode() for row in rows}

    def qr(self, shown=7, opened=0, pace=128, side=25, name="Tanvir Net", hosts=""):
        """Saves the payment QR in parts, as the panel does."""
        bits = bytearray((side * side + 7) // 8)
        for i in range(side * side):
            bits[i // 8] |= (i * i % 7 < 3) << 7 - i % 8
        data = bytes([shown, opened]) + pace.to_bytes(2, "big") + bytes([side]) + name.encode().ljust(120, b"\0") + \
            bytes(bits).ljust(1177, b"\0") + hosts.encode().ljust(300, b"\0")
        for i in range(0, len(data), 110):
            rc, _ = self.op(83, i.to_bytes(2, "big") + bytes([i + 110 >= len(data)]) + data[i:i + 110], 1)
            if rc:
                return rc
        got = self.op(82, b"\1", 2000)
        assert got == (0, data.ljust(1610, b"\0")), got
        return 0

    def claims(self, after=0):
        rc, data = self.op(84, after.to_bytes(8, "big"), 2000)
        assert not rc and len(data) == 1601, rc
        out = []
        for i in range(data[0]):
            r = data[6 + 319 * i:325 + 319 * i]
            number = lambda a, b: int.from_bytes(r[a:b], "big")
            out.append(dict(owner=number(0, 8), revision=number(8, 16), at=number(16, 24), day=number(24, 28), amount=number(28, 32),
                            due=number(32, 40), grace=r[40], refusals=r[41], customer=r[42:170].rstrip(b"\0").decode(),
                            name=r[170:290].rstrip(b"\0").decode(), last=r[290:294].decode(),
                            method=r[294], tx=r[295:319].rstrip(b"\0").decode()))
        return out

    def later(self, owner, revision, days):
        """Pay next month: the last day with internet, as days from today, or None for the usual grace days."""
        until = 0 if days is None else int(time.strftime("%Y%m%d", time.gmtime(time.time() + 21600 + 86400 * days)))
        rc, data = self.op(86, owner.to_bytes(8, "big") + revision.to_bytes(8, "big") + until.to_bytes(4, "big"), 45)
        if rc:
            return -rc
        assert not self.op(15, owner.to_bytes(8, "big") + data[:16], 8)[0]
        return data[24], int.from_bytes(data[25:33], "big")  # Unpaid months and their price.

    def refuse(self, claim):
        rc, data = self.op(85, b"".join(claim[k].to_bytes(8, "big") for k in ("owner", "revision", "at")), 1)
        return -rc if rc else data[0]

    def receive(self, claim, amount=None):
        """Received, turn on: the usual review and its confirmation."""
        reference = f"Bangla QR {claim['last']}".encode()
        rc, data = self.op(9, claim["owner"].to_bytes(8, "big") + claim["revision"].to_bytes(8, "big") +
                           (amount or claim["amount"]).to_bytes(8, "big") + b"\1\2\5" + reference, 96)
        assert not rc, rc
        assert not self.op(10, claim["owner"].to_bytes(8, "big") + data[80:96], 81)[0]

    def restore(self):
        handle = self.review()
        rc = self.op(27, handle)[0]
        if not rc:
            self.login()
        return rc


def rows(path=db):
    assert sql(path, "PRAGMA integrity_check") == [["ok"]]
    return sql(path, "SELECT owner FROM portal_ack WHERE paid_through>0 ORDER BY owner")


def sql(path, text):
    """Read as the service user, never as root."""
    code = ("import json,sqlite3,sys\nc=sqlite3.connect(sys.argv[1],timeout=5)\n"
            "print(json.dumps(c.execute(sys.argv[2]).fetchall()))")
    out = subprocess.run([sys.executable, "-c", code, path, text], capture_output=True, check=True, timeout=20, **user)
    return json.loads(out.stdout)


def hold(seconds, code):
    p = spawn(sys.executable, "-c", code + f"\nprint('held',flush=True)\nimport time\ntime.sleep({seconds})",
              stdout=subprocess.PIPE, cwd=state, **user)
    assert p.stdout.readline() == b"held\n"
    return p


try:
    ip("link", "set", "lo", "up")
    # A bridge without an address of its own takes the lowest one of its ports. It would change with a later
    # port, and phones would keep asking the old one for some seconds.
    ip("link", "add", "customer", "address", "02:ab:00:00:00:fe", "type", "bridge")
    ip("addr", "add", f"{ADDRESS}/24", "dev", "customer")
    ip("link", "set", "customer", "up")
    ip("link", "add", "management", "type", "bridge")
    ip("addr", "add", "10.23.1.1/24", "dev", "management")
    ip("link", "set", "management", "up")
    stations = [Station(n) for n in range(1, 5)]
    one, two, free, four = stations
    unknown = Station(9)
    usual()

    assert command(*args()) == 1 and not state.exists()  # No store.
    assert command("bootstrap", lab, program="admin", input=password) == 0
    for path in (runtime,):
        subprocess.run(["mkdir", "-m", "700", path], check=True, **user)
    assert command(db, program="store") == 0
    for bad in (args("lo"), args("management", "management"), args("customer", "customer"), args("customer", "lo"),
                args(address="0.0.0.0"), args(address="10.23.1.1"), args(address="10.23.2.7"), args(address="::"),
                args(port=80), args(port=0), args(port="8080x"), args("absent"), args(other="absent"),
                args(file="dhcp.leases"), args(store=lab / "none"), args(store=home), args()[:5], [""]*6):
        assert command(*bad) == 1, bad
    assert command(*args(), user=0, group=0) == 1
    print("PASS refused loopback, wildcard, shared, absent or foreign interfaces, low ports, root and missing store")

    service = portal()
    listening = subprocess.run(["ss", "-Hltn"], capture_output=True, text=True).stdout.split()
    assert listening.count("LISTEN") == 1 and f"{ADDRESS}%customer:{PORT}" in listening, listening
    # The writer has not prepared its tables, then the clock is not set.
    neutral(one.get(), 503, LATER)
    admin = Admin()
    neutral(one.get(), 503, LATER)
    neutral(unknown.get(), 503, LATER)
    assert one.again == "30; url=/"
    one.browse("later")
    mark.touch()
    assert one.notice()
    db.rename(state / "aside.db")
    neutral(one.get(), 503, LATER)
    (state / "aside.db").rename(db)
    db.chmod(0o644)
    neutral(one.get(), 503, LATER)
    db.chmod(0o600)
    print("PASS one device-bound listener and a neutral page for an unset clock, new, missing or exposed store")

    token = one.notice()
    assert token and two.notice() is None
    assert one.get()[1].count("<form") == 1 and "ইন্টারনেটের মেয়াদ শেষ" in two.get()[1]
    assert two.again == "4; url=/" and one.again == "10; url=/done"
    neutral(free.get(), 200, NONE, free.n)
    neutral(unknown.get(), 403, START)
    assert free.again is None and unknown.again == "4; url=/"
    assert "আপনার ইন্টারনেট সক্রিয় করতে যোগাযোগ করুন।" in unknown.get()[1] and "tel:" not in unknown.get()[1]
    # The address comes from the kernel. Nothing in the request changes it, nobody sees another one.
    assert f"<code>{unknown.mac.upper()}</code><b>Private MAC</b>" in unknown.get("X-Client-MAC: 04:00:00:00:00:01\r\n")[1]
    assert unknown.get()[1].count("<code>") == 1 and not any(s.mac.upper() in unknown.get()[1] for s in stations)
    for quiet in (one, two, free):
        assert "MAC" not in quiet.get()[1]
    # Without a lease the kernel still knows the device. After a restart of the router that is everybody.
    usual(skip=(unknown, one))
    neutral(unknown.get(), 403, START)
    assert one.notice()
    # Somebody else has this address, so nothing is said.
    write_leases([(int(time.time())+3600, one.mac, unknown.address)])
    neutral(unknown.get(), 403, STRANGER)
    assert "ফোনের ওয়াই-ফাই একবার বন্ধ করে আবার চালু করুন।" in unknown.get()[1] and unknown.again is None
    assert "MAC" not in unknown.get()[1]
    unknown.browse("unknown")
    usual()
    for spoof in ("X-Forwarded-For: 10.23.2.11\r\n", "Forwarded: for=10.23.2.11\r\n", "X-Real-IP: 10.23.2.11\r\n"):
        assert unknown.get(spoof)[0] == 400 and two.get(spoof)[0] == 400
    for ignored in ("X-Client-MAC: 02:ab:00:00:00:01\r\n", "Cookie: owner=1\r\n"):
        neutral(unknown.get(ignored), 403, START)
        assert NAMES[2] in two.get(ignored)[1]
    # The reminder goes away and leaves the way back to the details, which stay.
    assert "<i>১০<br>৯<br>" in one.get()[1] and "href=/bill>" in one.get()[1]
    status, body = one.get(path="/bill")
    assert status == 200 and NAMES[1] in body and "<details open>" in body and one.again is None and "timer" not in body
    neutral(one.get(path="/done"), 200, OVER)
    assert "href=/bill>" in one.get(path="/done")[1] and one.again is None
    neutral(free.get(path="/done"), 200, OVER)
    assert "href=/bill>" not in free.get(path="/done")[1]
    # Never said to somebody without internet.
    for station in (two, unknown):
        assert station.get(path="/done") == (303, "") and "\r\nLocation: /\r\n" in station.head + "\r\n"
    # A device with internet gets to every other site, with its own method and address.
    for station in (one, free):
        for raw in ("GET /a/b?c=1 HTTP/1.1", "HEAD / HTTP/1.1", "POST /send HTTP/1.1\r\nContent-Length: 2"):
            assert station.raw(raw.encode() + b"\r\nHost: site.example:80\r\n\r\n" + b"xx" * raw.count("Length")) == (307, "")
            assert f"\r\nLocation: http://site.example:80{raw.split()[1]}\r\n" in station.head + "\r\n", station.head
    for station in (two, unknown):
        assert station.raw(b"GET /a HTTP/1.1\r\nHost: site.example\r\n\r\n") == (302, "")
        assert station.raw(b"HEAD /a HTTP/1.1\r\nHost: site.example\r\n\r\n") == (302, "")
    # A page of another site only gets the address of the notice, nothing about a customer.
    # The pictures and fonts of the page, also for a device without internet. No other file.
    assert len(LOOK) == 11
    for path, data in LOOK.items():
        for host in (HOST, "site.example"):
            reply = one.picture(path, host)
            if host != HOST:
                assert reply.startswith((b"HTTP/1.1 302 ", b"HTTP/1.1 307 ")), (path, reply[:80])
                continue
            head, body = reply.split(b"\r\n\r\n", 1)
            kind = b"image/webp" if path.endswith("webp") else b"font/woff2"
            assert head.startswith(b"HTTP/1.1 200 OK\r\nContent-Type: " + kind + b"\r\n"), (path, head)
            assert b"Content-Length: %d\r\n" % len(data) in head and body == data, (path, len(body))
            assert b"immutable" in head and b"nosniff" in head and b"Set-Cookie" not in head, head
    for path in ("/look/", "/look/none.webp", "/look/../portal", "/look/sat.webp.gz", "/look/OFL.txt"):
        assert one.picture(path).startswith((b"HTTP/1.1 404 ", b"HTTP/1.1 400 ")), path
    print("PASS pictures and fonts of the page byte for byte, and no other file")
    reply = one.raw(b"GET /generate_204 HTTP/1.1\r\nHost: evil.example\r\n\r\n")
    assert reply == (302, "") and f"\r\nLocation: http://{HOST}/\r\n" in one.head + "\r\n", one.head
    apple = one.raw(b"GET /hotspot-detect.html HTTP/1.0\r\nHost: captive.apple.com\r\nConnection: close\r\n"
                    b"User-Agent: CaptiveNetworkSupport-443.0.1 wispr\r\n\r\n")
    assert apple == (302, "") and f"\r\nLocation: http://{HOST}/\r\n" in one.head + "\r\n", one.head
    # It may follow with the old protocol too.
    assert "<h1>" in two.raw(f"GET / HTTP/1.0\r\nHost: {HOST}\r\nConnection: close\r\n\r\n".encode())[1]
    assert NAMES[2] in two.raw(f"GET / HTTP/1.0\r\nHost: {HOST}\r\n\r\n".encode())[1]
    assert two.raw(b"POST /ack HTTP/1.1\r\nHost: evil.example\r\n\r\n") == (302, "")
    assert one.raw(b"POST /ack HTTP/1.1\r\nHost: evil.example\r\n\r\n")[0] == 307 and rows() == []
    for path in ("/api/login", "/app.js", "/index.html", "/ack/", "/../"):
        assert one.raw(f"GET {path} HTTP/1.1\r\nHost: {HOST}\r\n\r\n".encode())[0] == 404
    print("PASS two customers see only their own notice, spoofed headers and admin paths give nothing")

    # The owner's own words for a new device. A blocked customer is told so, without a bill.
    phone = "+৮৮০ ১৭০০ ০০০০০০"
    saved = sql(db, "SELECT payload FROM portal_settings")[0][0]
    assert saved.count("\x1f") == 7  # As earlier packages wrote it.
    assert admin.texts(lambda s: s + "\x1fশুধু শিরোনাম") == 4
    assert admin.texts(lambda s: s.replace("\x1f", "\x1f"+phone, 1) + "\x1fনতুন <b>\x1fএক\nদুই {name}") == 0
    neutral(unknown.get(), 403, "নতুন &lt;b&gt;")
    assert "<p>এক\nদুই {name}</p>" in unknown.get()[1] and "tel:+8801700000000" in unknown.get()[1]
    neutral(free.get(), 200, NONE, free.n)
    assert command(db, "block", "4", program="store") == 0
    neutral(four.get(), 403, BLOCKED, four.n)
    assert f"<code>{four.mac.upper()}</code>" in four.get()[1]
    assert phone in four.get()[1] and "নতুন" not in four.get()[1] and four.again == "4; url=/"
    assert command(db, "open", "4", program="store") == 0 and four.notice()
    assert admin.texts(lambda s: "\x1f".join(s.split("\x1f")[:8])) == 0
    assert sql(db, "SELECT payload FROM portal_settings")[0][0] == saved.replace("\x1f", "\x1f"+phone, 1)
    neutral(unknown.get(), 403, START)
    # The words of Portal texts: at once, as text only. A file that was damaged counts as none.
    own = lambda *words: b"KPW\1" + b"".join(bytes([n]) + len(t.encode()).to_bytes(2, "big") + t.encode() for n, t in words)
    file = state/"words"
    file.write_bytes(own((69, "অচেনা <i>"), (99, "লিখুন"), (113, "https://wa.me/8801812345678"), (114, "n")))
    file.chmod(0o600)
    os.chown(file, uid, gid)
    answer = unknown.get()
    neutral(answer, 403, START)
    assert "অচেনা &lt;i&gt;" in answer[1] and "whatsapp://send?phone=8801812345678" in answer[1] and "লিখুন</a>" in answer[1], answer
    assert "whatsapp" not in four.get()[1]
    file.write_bytes(own((69, "অচেনা"))[:-1])
    neutral(unknown.get(), 403, START)
    assert "অনিবন্ধিত" in unknown.get()[1] and "অচেনা" not in unknown.get()[1]
    file.unlink()
    token = one.notice()
    print("PASS own words and phone for a device that is not registered, fixed ones for a blocked customer")

    # No lease, an old one or a second one of the same device: a router with an address set by hand, or a restart here.
    now = int(time.time())
    good = (now+3600, one.mac, one.address)
    for table in ([], [(now-1, *good[1:])], [(now-1, two.mac, one.address)], [(now+3600, one.mac, "10.23.2.50")],
                  [good, (now+3600, one.mac, "10.23.2.50")]):
        write_leases(table)
        token = one.notice()
        assert token
    # An address that is leased to another device hides the notice from a real, unchanged station.
    for table in ([(now+3600, two.mac, one.address)], [(0, two.mac, one.address)], [good, (now+3600, two.mac, one.address)]):
        write_leases(table)
        neutral(one.get(), 403, STRANGER)
        neutral(one.ack(token), 403, STRANGER)
        write_leases([good])
        token = one.notice()
    leases.write_text("damaged\n")
    neutral(one.get(), 503, LATER)
    leases.unlink()
    neutral(one.get(), 503, LATER)
    usual()
    # The unknown device takes the address of customer 1 with its own link address.
    ip("link", "set", "uplink", "down", ns=one.ns)
    ip("addr", "flush", "dev", "uplink", ns=unknown.ns)
    ip("addr", "add", f"{one.address}/24", "dev", "uplink", ns=unknown.ns)
    ip("neigh", "flush", "dev", "customer")
    neutral(unknown.get(), 403, STRANGER)
    ip("addr", "flush", "dev", "uplink", ns=unknown.ns)
    ip("addr", "add", f"{unknown.address}/24", "dev", "uplink", ns=unknown.ns)
    ip("link", "set", "uplink", "up", ns=one.ns)
    ip("neigh", "flush", "dev", "customer")
    print("PASS a missing or old lease is no obstacle, an address of another device and a damaged file reveal nothing")

    token = one.notice()
    assert rows() == []
    for origin in (None, "null", "http://evil.example", "https://"+HOST, "http://"+ADDRESS):
        assert one.ack(token, origin)[0] == 403
    assert one.ack(token, extra="Sec-Fetch-Site: cross-site\r\n")[0] == 403
    neutral(one.ack("0"*32), 409, OLD)
    neutral(four.ack(token), 409, OLD)
    neutral(unknown.ack(token), 409, OLD)
    tabs = [one.notice(), one.notice()]
    assert rows() == [] and token not in tabs
    # The review of a restore is older than the acknowledgment, so it lapses.
    assert admin.op(25, b"\x01")[0] == 0
    handle = admin.review()
    assert one.ack(token)[0] == 303 and rows() == [[1]]
    for old in (token, *tabs):
        neutral(one.ack(old), 409, OLD)
    assert one.notice() is None and rows() == [[1]]
    assert admin.op(27, handle)[0] == 4 and admin.process.poll() is None
    print("PASS acknowledgment once, no replay, foreign token or cross-origin write, writer review expires safely")

    # Contention. The portal gives up quickly and never leaves a journal.
    token = four.notice()
    busy = hold(3, "import sqlite3\nc=sqlite3.connect('billing.db',isolation_level=None)\nc.execute('BEGIN IMMEDIATE')")
    assert four.notice()  # Readers continue beside a writer.
    begin = time.monotonic()
    neutral(four.ack(token), 503, LATER)
    assert time.monotonic()-begin < 3
    busy.wait()
    token = four.notice()
    busy = hold(2, "import fcntl\nf=open('.guard','r+')\nfcntl.flock(f,fcntl.LOCK_EX)")
    begin = time.monotonic()
    neutral(four.ack(token), 503, LATER)
    assert admin.restore() == 0 and time.monotonic()-begin > 1.5  # Waited for the guard.
    busy.wait()
    assert rows() == [] and rows(state / "before-restore/ledger.db") == [[1]]
    # A page from before a restore cannot write into the restored records.
    token = four.notice()
    assert one.ack(one.notice())[0] == 303
    assert admin.restore() == 0
    neutral(four.ack(token), 409, OLD)
    assert rows() == [] and not (state / "billing.db-journal").exists()
    print("PASS bounded waits, restore during a session, stale page refused after the swap")

    # Acknowledge as fast as possible while the store is replaced repeatedly.
    done, results = threading.Event(), {}
    def press(station):
        while not done.is_set():
            status, body = station.get()
            found = re.search(r'value=([0-9a-f]{32})>', body)
            if found:
                status = station.ack(found[1])[0]
            assert status in (200, 303, 409, 503), (status, service.poll())
            results[status] = results.get(status, 0)+1
    workers = [threading.Thread(target=press, args=(s,)) for s in (one, four)]
    for w in workers:
        w.start()
    restored = 0
    for _ in range(25):
        rc = admin.restore()
        assert rc in (0, 4), rc
        restored += not rc
        assert admin.process.poll() is None and service.poll() is None
        assert set(map(tuple, rows())) <= {(1,), (4,)}
    done.set()
    for w in workers:
        w.join()
    assert restored > 5 and results.get(303, 0) > 5, (restored, results)
    assert not (state / "billing.db-journal").exists()
    print(f"PASS {restored} restores during {results[303]} acknowledgments, records intact")
    while admin.restore():
        pass

    slow = one.child("slow", stdout=subprocess.PIPE, text=True)
    assert slow.stdout.readline() == "held\n"
    begin = time.monotonic()
    assert two.notice() is None and time.monotonic()-begin < 1
    neutral(four.raw(b"GET / HTTP/1.1\r\nX: " + b"a"*9000 + b"\r\n\r\n"), 431, "অনুরোধটি নেওয়া যায়নি")
    left, seconds = slow.stdout.readline().split()
    assert left == "0" and float(seconds) < 7, (left, seconds)
    assert one.notice()
    print("PASS ten slow connections from one device are capped, cut off and do not delay others")

    # Connections that a phone opened in advance make room for the next one, also when all places are taken.
    def idle(station, count, *addresses):
        p = station.child("idle", str(count), *(addresses or [station.address]),
                          stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
        assert p.stdout.readline() == "held\n"
        return p
    def probe(station):
        begin = time.monotonic()
        assert station.raw(PROBE)[0] == 302 and time.monotonic()-begin < 1, time.monotonic()-begin
    quiet = idle(one, 8)
    for _ in range(3):
        probe(one)
    quiet.kill()
    crowd = [f"10.23.2.{n}" for n in range(101, 107)]
    for address in crowd:
        ip("addr", "add", f"{address}/24", "dev", "uplink", ns=unknown.ns)
    time.sleep(.2)
    last, quiet = idle(two, 1), idle(unknown, 8, *crowd)
    probe(one)
    # One device takes only what others have in excess, never the only connection of another.
    greedy = idle(four, 30)
    probe(one)
    assert last.communicate("\n", timeout=5)[0] == "b'HTTP/1.1 302'\n"
    quiet.kill()
    greedy.kill()
    print("PASS unused connections of one or many phones do not delay a phone that asks")

    for station, who in ((four, "grace"), (free, "free")):
        station.browse(who)
    assert rows() == [[4]]
    changed = []
    two.browse("expired", lambda: changed.append(command(db, "pay", "2", program="store")))
    unknown.browse("new", lambda: changed.append(command(db, "register", "9", program="store")))
    assert changed == [0, 0]
    print("PASS Bengali pages, acknowledgment, a payment and a registration that show by themselves in Chrome at 360px, "
          "one origin, no script or cookie")

    # The payment QR. A customer says that they paid, and only the owner opens the internet.
    paid = lambda owner: sql(db, f"SELECT until_day,credit,months,amount FROM ledger WHERE id={owner} ORDER BY rev DESC LIMIT 1")[0]
    assert admin.op(25, b"\x01")[0] == 0 and command(db, "expire", "2", program="store") == 0
    assert "class=qr" not in two.get()[1] and two.went(two.get(path="/paid"), "/") and two.went(two.get(path="/sent"), "/")
    assert two.went(two.tell(), "/sent") and admin.claims() == []  # Without a code there is nothing to tell.
    assert admin.op(83, b"\0\1\1" + bytes(9))[0] == 4 and admin.qr(shown=9) == 4 and admin.qr(hosts="10.0.0.1") == 4
    assert admin.qr(opened=11) == 0 and (state / "payqr").stat().st_mode & 0o777 == 0o600
    status, body = two.get()
    assert status == 200 and "class=qr" in body and "Kahaf" not in body and two.again == "4; url=/"
    # Which sites stay open without a plan is not told, by wish of the owner (2027-01-02).
    assert "<i>বিকাশ</i>" not in body and "WhatsApp লেখা" not in body and "মেয়াদ শেষেও" not in body
    assert "QR দিয়ে বিল দিন" in one.get()[1] and "class=qr" not in one.get()[1] and "class=qr" in one.get(path="/bill")[1]
    for station in (free, unknown):
        assert "class=qr" not in station.get()[1] and station.went(station.get(path="/paid"), "/")
        assert station.went(station.tell(), "/sent") and station.went(station.get(path="/sent"), "/")
    assert two.get(path="/paid")[0] == 200 and two.again is None  # Nothing moves while somebody types.
    for origin in (None, "null", "http://evil.example"):
        assert two.tell(origin=origin)[0] == 403
    for wrong in (dict(name=""), dict(name="ক" * 41), dict(name="a\nb"), dict(amount="0"), dict(amount="12.5"), dict(amount="99999999"),
                  dict(last="123"), dict(last="abcd"), dict(body="name=%zz&amount=1&last=1234"), dict(body="name=a&last=1234"), dict(body="x")):
        status, body = two.tell(**wrong)
        assert status == 200 and "role=alert" in body and "<form" in body, (wrong, status)
    assert "&lt;script&gt;" in two.tell("<script>", "0")[1] and admin.claims() == []
    assert two.went(two.tell("  রহিম উদ্দিন ", "৳ ১,০০০", "+880 1711-234821", more="&way=2&tx=+dlk-7x2 ab9".replace(" ", "+")), "/sent")
    assert two.went(two.tell("অন্য", "1", "9999"), "/sent")  # The first one stays.
    claim, = admin.claims()
    assert {k: claim[k] for k in ("owner", "amount", "due", "grace", "refusals", "customer", "name", "last", "method", "tx")} == dict(
        owner=2, amount=1000, due=502, grace=0, refusals=0, customer="গ্রাহক দুই", name="রহিম উদ্দিন", last="4821", method=2, tx="DLK7X2AB9"), claim
    assert "DLK7X2AB9" in two.get(path="/sent")[1]
    assert "ধন্যবাদ, আমরা জেনেছি" in two.get()[1] and two.again == "3; url=/sent" and two.went(two.get(path="/bill"), "/sent")
    assert "৳" not in unknown.get()[1] and "রহিম" not in one.get()[1]
    before = paid(2)
    assert two.get(path="/done") == (303, "") and paid(2) == before  # Nothing is open yet.
    for i in range(3):
        assert admin.refuse(claim) == 1 and admin.refuse(claim) == 2 and admin.claims() == []
        assert "টাকা পাওয়া যায়নি" in two.get()[1] and "class=qr" in two.get(path="/bill")[1]
        assert two.went(two.tell("রহিম", "502", "4821"), "/sent")
        if i < 2:
            claim, = admin.claims()
            assert claim["refusals"] == i + 1
    assert admin.claims() == [] and "href=/paid" not in two.get(path="/bill")[1] and two.went(two.get(path="/paid"), "/bill")
    (state / "payclaims").unlink()
    two.browse("pays", lambda: admin.receive(dict(admin.claims()[0], last="4821 tx00770077")))
    assert admin.claims() == [] and paid(2)[1:] == [0, 1, 502] and "টাকা" not in two.get()[1]
    # In the grace period the bill grows at midnight. What was the whole bill yesterday still is.
    # The transaction ID of a payment that was saved already. A sign that no ID has leaves it out.
    assert one.went(one.tell("করিম", "501", "0007", more="&way=3&tx=tx00770077"), "/sent") and "ইন্টারনেট চালুই আছে" in one.get(path="/sent")[1]
    assert "বিল পরিশোধের সময় হয়েছে" in one.get()[1]
    claim, = admin.claims()
    assert claim["grace"] == 5 and claim["method"] == 3 and claim["tx"] == "TX00770077" and claim["due"] == 518, claim
    file = bytearray((state / "payclaims").read_bytes())
    at = file.index(claim["day"].to_bytes(4, "big"), 4 + 32)
    file[at:at + 4] = int(time.strftime("%Y%m%d", time.gmtime(time.time() + 21600 - 86400))).to_bytes(4, "big")
    (state / "payclaims").write_bytes(file)
    claim, = admin.claims()
    assert claim["due"] == 501
    end = paid(1)[0]
    admin.receive(claim, 500)  # Another amount than the customer wrote gets no old price, and too little opens nothing.
    assert paid(1) == [end, 500, 0, 500] and admin.claims() == []
    assert admin.restore() == 0
    claim, = admin.claims()  # The records are as they were, and so is the question.
    admin.receive(claim)
    assert paid(1)[1:] == [0, 1, 501] and paid(1)[0] > end and admin.claims() == []
    assert admin.restore() == 0 and one.notice() and rows() == [[4]]
    (state / "payclaims").unlink()
    print("PASS payment QR: only with a bill, checked fields, one question, three refusals, the owner opens, the price of the day")

    # Pay next month. The page comes as in the grace period, with the months instead of single days.
    rev = lambda owner: sql(db, f"SELECT max(rev) FROM ledger WHERE id={owner}")[0][0]
    assert admin.later(1, rev(1) + 1, 9) < 0 and admin.later(1, rev(1), 400) < 0 and admin.later(1, rev(1), -2) < 0
    assert admin.later(1, rev(1), 9) == (1, 501)
    status, body = one.get()
    assert status == 200 and "আপনার ১ মাসের বিল বাকি" in body and "বিল দেওয়ার শেষ তারিখ" in body and "বাড়তি" not in body, body[-3000:]
    assert "class=qr" not in body and "class=qr" in one.get(path="/bill")[1]
    assert one.went(one.tell("করিম", "500", "0007"), "/sent")
    claim, = admin.claims()
    assert claim["grace"] == 3 and claim["due"] == 501, claim
    (state / "payclaims").unlink()
    assert admin.later(1, rev(1), -1) == (1, 501)  # Off now: the months first, the code behind a button.
    status, body = one.get()
    assert status == 200 and "১ মাসের বিল দিলে সংযোগ আবার চালু হবে" in body and "class=qr" not in body and "href=/bill" in body
    status, body = one.get(path="/bill")
    assert status == 200 and "class=qr" in body and "href=/paid" in body
    assert admin.later(1, rev(1), None) == (0, 518) and "মাসের বিল বাকি" not in one.get()[1]
    assert admin.restore() == 0 and one.notice() and rows() == [[4]]
    (state / "payqr").unlink()
    print("PASS pay next month: months on the page, the code behind a button after the last day, and the usual days again")

    # A guest code. New devices of a free customer register themselves with it.
    five, six, seven = [Station(20+n, f"02:ab:00:00:02:0{n}") for n in (5, 6, 7)]
    ask_guest, wrong, full, wait = "আপনি কি গেস্ট?", "কোডটি মেলেনি", "আর ডিভাইস যোগ করা যাবে না", "১০ মিনিট পরে"
    owners = lambda: dict(sql(db, "SELECT mac,owner FROM device WHERE id>9 AND mac IS NOT NULL"))
    label = lambda station: station.mac.upper().replace(":", "")
    assert command(db, "share", "20", program="store") == 0
    # Nothing is offered while no customer has a code.
    neutral(five.get(), 403, START)
    assert ask_guest not in five.get()[1] and five.went(five.get(path="/guest"), "/") and five.went(five.join("K7M4PQ"), "/")
    assert admin.codes() == {} and admin.code(20, "K7M4PQ") == 1 and admin.code(20, "K7M4PQ") == 1
    assert admin.code(3, "k7m4pq") == 2 and admin.code(1, "1234") == 3 and admin.code(99, "1234") == 3
    for bad in ("ABC", "AB_CD", "AB\0CD"):
        assert admin.code(20, bad) == -4, bad
    assert admin.code(3, "0000") == 1 and admin.codes() == {3: "0000", 20: "K7M4PQ"} and admin.codes(3) == {20: "K7M4PQ"}
    assert admin.code(3, "") == 1 and admin.codes() == {20: "K7M4PQ"}
    assert sql(db, "SELECT seen_day FROM portal_ack WHERE owner=20 AND paid_through=-1") != []
    # For new devices only. Everybody else is told about the own connection.
    assert ask_guest in five.get()[1] and "<form" not in five.get()[1] and five.again == "4; url=/"
    assert "<form" in five.get(path="/guest")[1] and five.again is None and five.went(five.get(path="/welcome"), "/")
    assert command(db, "block", "3", program="store") == 0
    neutral(free.get(), 403, BLOCKED, free.n)
    for station in (one, free):
        assert ask_guest not in station.get()[1] and station.went(station.get(path="/guest"), "/")
    assert free.went(free.join("K7M4PQ"), "/welcome") and free.went(free.get(path="/welcome"), "/")
    assert command(db, "open", "3", program="store") == 0
    for origin in (None, "null", "http://evil.example"):
        assert five.join("K7M4PQ", origin)[0] == 403
    neutral(five.join("K7M4P"), 403, START)
    assert wrong in five.join("K7M4P")[1] and owners() == {}
    five.browse("guest")
    assert owners() == {label(five): 20} and five.went(five.join("K7M4PQ"), "/welcome")
    # An address that is leased to another device cannot join. The own one can, with Bengali digits too.
    write_leases([(int(time.time())+3600, one.mac, six.address)])
    neutral(six.join("K7M4PQ"), 403, STRANGER)
    usual()
    assert six.went(six.join("K\u09edm\u09ea pq"), "/welcome") and owners() == {label(five): 20, label(six): 20}
    assert full in seven.join("K7M4PQ")[1]  # Two devices are the limit of this customer.
    # The code of a blocked customer does not work, and nobody can go on guessing.
    assert command(db, "block", "20", program="store") == 0
    neutral(five.get(), 403, BLOCKED)
    assert ask_guest not in seven.get()[1] and seven.went(seven.join("K7M4PQ"), "/")
    assert command(db, "open", "20", program="store") == 0
    for guess in ("AAAA", "AAAB", "%%%", "\u0995" * 9):
        assert wrong in seven.join(guess)[1], guess
    assert wait in seven.join("K7M4PQ")[1] and wait in seven.join("AAAA")[1]
    assert len(owners()) == 2 and full not in seven.get(path="/guest")[1]
    # A backup carries the code. A changed code comes back with a restore, and the devices stay.
    assert admin.op(25, b"\x01")[0] == 0 and admin.code(20, "RAHIM") == 1 and admin.codes() == {20: "RAHIM"}
    assert admin.restore() == 0 and admin.codes() == {20: "K7M4PQ"} and len(owners()) == 2
    assert sql(db, "SELECT count(*) FROM audit WHERE owner=20") == [[3]]
    print("PASS guest code: unique, for free customers, five guesses, device limit, blocked customer, backup, joined in Chrome")

    # A network reload recreates the bridge under the running service.
    ip("link", "del", "customer")
    time.sleep(2.5)
    assert service.poll() is None
    assert not subprocess.run(["ss", "-Hltn", f"sport = :{PORT}"], capture_output=True).stdout
    ip("link", "add", "customer", "address", "02:ab:00:00:00:fe", "type", "bridge")
    ip("addr", "add", f"{ADDRESS}/24", "dev", "customer")
    ip("link", "set", "customer", "up")
    for n in (1, 2, 3, 4, 9):
        ip("link", "set", f"port{n}", "master", "customer")
    time.sleep(3)
    assert one.notice()
    stop(service)
    assert one.get()[0] is None

    print("PASS interface recreation and clean stop")

    # The whole way of a phone in the grace period, with the real rules and the real page.
    service = portal()
    if four.notice():
        assert four.ack(four.notice())[0] == 303  # Read before. It is shown on each connection anyway.
    world = spawn("unshare", "--net", "sh", "-c", "echo ready; exec sleep 600", stdout=subprocess.PIPE)
    assert world.stdout.readline() == b"ready\n"
    ip("link", "add", "wan", "type", "veth", "peer", "name", "uplink", "netns", str(world.pid))
    ip("addr", "add", "192.0.2.1/24", "dev", "wan")
    ip("link", "set", "wan", "up")
    ip("link", "set", "uplink", "up", ns=world)
    for address in ("192.0.2.2", "192.0.2.3", "192.0.2.4", "192.0.2.5", "192.0.2.6"):
        ip("addr", "add", address + "/24", "dev", "uplink", ns=world)
    ip("route", "add", "10.23.2.0/24", "via", "192.0.2.1", ns=world)
    for station in (four, free):
        ip("route", "add", "default", "via", ADDRESS, ns=station.ns)
    Path("/proc/sys/net/ipv4/ip_forward").write_text("1")
    server = spawn("nsenter", "-t", str(world.pid), "-n", sys.executable, "-c", """
import http.server
class Site(http.server.BaseHTTPRequestHandler):
    def answer(self):
        check = self.path in ("/generate_204", "/hotspot-detect.html")
        body = b"" if check else (self.command + " " + self.path).encode()
        self.send_response(204 if check else 200)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)
    do_GET = do_POST = do_HEAD = answer
    def log_message(self, *unused): pass
s = http.server.ThreadingHTTPServer(("0.0.0.0", 80), Site)
print("ready", flush=True)
s.serve_forever()
""", stdout=subprocess.PIPE)
    assert server.stdout.readline() == b"ready\n"
    noted = build / "noted"
    noted.mkdir(mode=0o700)
    os.chown(noted, uid, gid)
    # As on the router, where every user may write there.
    rules = spawn(build / "policy", "customer", state, noted, ADDRESS, str(PORT))

    def table():
        out = subprocess.run(["nft", "list", "table", "netdev", "kahaf_policy"], capture_output=True, timeout=10)
        return out.stdout.decode()

    def quiet():
        for _ in range(200):
            assert rules.poll() is None
            text = table()
            if "set seen" in text and four.mac not in re.search(r"set seen \{.*?\n\t\}", text, re.S)[0]:
                return
            time.sleep(.1)
        raise AssertionError(text)

    for check, how, app in (("/generate_204", "press", "192.0.2.3"), ("/hotspot-detect.html", "wait", "192.0.2.4")):
        quiet()
        ip("neigh", "flush", "dev", "customer")
        phone = spawn("nsenter", "-t", str(four.ns.pid), "-n", sys.executable, __file__, "phone", check, how,
                      "192.0.2.2", app, "192.0.2.6", env=env)
        assert phone.wait(timeout=60) == 0, table()
    print("PASS a phone in the grace period: check, page, countdown or button, check succeeds. Its apps go on")

    # An old router of a customer, with its own network, name server 8.8.8.8 and an address set by hand. The
    # phone behind it is unknown here, only the router counts.
    spawn(sys.executable, "-c", """
import socket, sys
s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
s.bind((sys.argv[1], 53))
while True:
    data, peer = s.recvfrom(512)
    s.sendto(data[:2] + b"\\x81\\x80\\0\\x01\\0\\x01" + bytes(4) + data[12:] + b"\\xc0\\x0c\\0\\x01\\0\\x01\\0\\0\\0\\x05\\0\\x04" + socket.inet_aton("192.0.2.2"), peer)
""", ADDRESS)
    router = Station(8)
    ip("route", "add", "default", "via", ADDRESS, ns=router.ns)
    inner = spawn("unshare", "--net", "sh", "-c", "echo ready; exec sleep 600", stdout=subprocess.PIPE)
    assert inner.stdout.readline() == b"ready\n"
    ip("link", "add", "lan", "netns", str(router.ns.pid), "type", "veth", "peer", "name", "wifi", "netns", str(inner.pid))
    for name, address, ns in (("lan", "192.168.0.1/24", router.ns), ("wifi", "192.168.0.100/24", inner)):
        ip("addr", "add", address, "dev", name, ns=ns)
        ip("link", "set", name, "up", ns=ns)
    ip("route", "add", "default", "via", "192.168.0.1", ns=inner)
    subprocess.run(["nsenter", "-t", str(router.ns.pid), "-n", "sh", "-c", "echo 1 >/proc/sys/net/ipv4/ip_forward; "
        "nft 'add table ip nat; add chain ip nat out { type nat hook postrouting priority 100; }; "
        "add rule ip nat out oifname uplink masquerade'"], check=True, timeout=10)

    def behind(server="8.8.8.8"):
        return subprocess.run(["nsenter", "-t", str(inner.pid), "-n", sys.executable, __file__, "behind", server],
                              check=True, capture_output=True, timeout=30, text=True).stdout.strip()

    def listed(yes):
        for _ in range(100):
            assert rules.poll() is None
            if (router.mac in re.search(r"set allowed \{.*?\n\t\}", table(), re.S)[0]) == yes:
                return
            time.sleep(.1)
        raise AssertionError(table())

    assert behind() == behind(ADDRESS) == START  # Not registered.
    assert command(db, "late", "8", program="store") == 0
    listed(True)
    # In the grace period every phone that joins the Wi-Fi of the old router gets the page, although nothing
    # here shows that it joined. The others and the apps go on.
    android = "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/60.0.3112.32 Safari/537.36"
    iphone = "CaptiveNetworkSupport-481.40.17 wispr"
    page, empty = (302, ORIGIN + "/", ""), (204, None, "")

    def ask(path, agent, host="192.0.2.2", method="GET", accept="*/*"):
        code = ("import http.client,json,sys\nc=http.client.HTTPConnection(sys.argv[1],timeout=5)\n"
                "c.request(sys.argv[2],sys.argv[3],headers={'User-Agent':sys.argv[4],'Accept':sys.argv[5]})\n"
                "r=c.getresponse()\nprint(json.dumps([r.status,r.getheader('Location'),r.read().decode()]))")
        out = subprocess.run(["nsenter", "-t", str(inner.pid), "-n", sys.executable, "-c", code, host, method, path, agent, accept],
                             check=True, capture_output=True, timeout=10).stdout
        return tuple(json.loads(out))

    def close():
        assert "<h1>" + OVER in ask("/done", "Browser", f"{ADDRESS}:{PORT}")[2]

    for _ in range(3):  # Three phones, one after the other.
        assert ask("/generate_204", android) == page and ask("/hotspot-detect.html", iphone) == page
    assert ask("/generate_204", android, method="HEAD") == page and ask("/connecttest.txt", "Microsoft NCSI") == page
    assert behind(ADDRESS) == DUE
    # An app: one step more for a new address, then directly.
    assert ask("/feed", "App", "192.0.2.3") == (307, "http://192.0.2.3/feed", "")
    assert ask("/feed", "App", "192.0.2.3") == (200, None, "GET /feed") and ask("/generate_204", android) == page
    # One phone closes its page. Its next check succeeds as with the real server, that of a later phone does not.
    close()
    assert ask("/generate_204", android) == empty and ask("/ncsi.txt", "Microsoft NCSI") == (200, None, "Microsoft NCSI")
    assert ask("/connecttest.txt", "Microsoft NCSI") == (200, None, "Microsoft Connect Test")
    assert ask("/hotspot-detect.html", iphone) == (200, None, "<HTML><HEAD><TITLE>Success</TITLE></HEAD><BODY>Success</BODY></HTML>")
    assert ask("/generate_204", android, accept="text/html,application/xhtml+xml") == page  # Somebody opened it.
    time.sleep(4)
    assert ask("/generate_204", android) == page and ask("/hotspot-detect.html", iphone) == page
    # The same with the browser of a phone, twice.
    for how, app in (("press", "192.0.2.4"), ("wait", "192.0.2.5")):
        phone = spawn("nsenter", "-t", str(inner.pid), "-n", sys.executable, __file__, "phone", "/generate_204", how,
                      "192.0.2.2", app, "192.0.2.6", env=env)
        assert phone.wait(timeout=60) == 0, table()
        time.sleep(4)
    print("PASS grace period behind an old router: page for every phone that joins, internet for the others")
    assert command(db, "pay", "8", program="store") == 0
    for _ in range(50):
        if router.mac not in (re.search(r"set grace \{.*?\n\t\}", table(), re.S) or [""])[0]:
            break
        time.sleep(.1)
    assert behind(ADDRESS) == "online" and ask("/feed", "App") == (200, None, "GET /feed")
    assert command(db, "expire", "8", program="store") == 0
    listed(False)
    assert behind() == behind(ADDRESS) == "ইন্টারনেটের মেয়াদ শেষ"
    # Two access points in a row, LAN to LAN. They only pass frames on, so each phone is a device here.
    points = []
    for n in (1, 2):
        point = spawn("unshare", "--net", "sh", "-c", "echo ready; exec sleep 600", stdout=subprocess.PIPE)
        assert point.stdout.readline() == b"ready\n"
        ip("link", "add", "lan", "type", "bridge", ns=point)
        ip("link", "set", "lan", "up", ns=point)
        points.append(point)
    ip("link", "add", "first", "type", "veth", "peer", "name", "up1", "netns", str(points[0].pid))
    ip("link", "set", "first", "master", "customer", "up")
    ip("link", "set", "up1", "master", "lan", "up", ns=points[0])
    ip("link", "add", "down1", "netns", str(points[0].pid), "type", "veth", "peer", "name", "up2", "netns", str(points[1].pid))
    ip("link", "set", "down1", "master", "lan", "up", ns=points[0])
    ip("link", "set", "up2", "master", "lan", "up", ns=points[1])
    phones = [Station(6), Station(7)]
    for phone in phones:
        ip("link", "set", f"port{phone.n}", "nomaster")
        ip("link", "set", f"port{phone.n}", "netns", str(points[1].pid))
        ip("link", "set", f"port{phone.n}", "master", "lan", "up", ns=points[1])
        ip("route", "add", "default", "via", ADDRESS, ns=phone.ns)
        assert command(db, "late", str(phone.n), program="store") == 0
    for app, phone in (("192.0.2.3", phones[0]), ("192.0.2.4", phones[1]), ("192.0.2.5", phones[0])):
        for _ in range(200):
            seen = re.search(r"set seen \{.*?\n\t\}", table(), re.S)
            if seen and phone.mac not in seen[0] and phone.mac in re.search(r"set grace \{.*?\n\t\}", table(), re.S)[0]:
                break
            time.sleep(.1)
        p = spawn("nsenter", "-t", str(phone.ns.pid), "-n", sys.executable, __file__, "phone", "/generate_204", "press",
                  "192.0.2.2", app, "192.0.2.6", env=env)
        assert p.wait(timeout=60) == 0, table()
    print("PASS grace period behind two access points in a row: page for each phone, each time it joins")
    rules.terminate()
    assert rules.wait(timeout=15) == 0 and not table()
    stop(service)
    print("PASS a phone behind an old router with its own name server: page for a new and for an expired customer")

    # The release build, with its peak memory after normal use.
    service = portal("portal")
    for i in range(200):
        status, page = one.get()
        assert status == 200, (i, status, page, service.poll(), subprocess.run(
            ["ip", "-s", "neigh", "show", "dev", "customer"], capture_output=True, text=True, timeout=5).stdout)
    peak = re.search(r"VmHWM:\s+(\d+)", Path(f"/proc/{service.pid}/status").read_text())
    assert int(peak[1]) < 16384, peak[0]
    assert one.ack(one.notice())[0] == 303
    assert command(db, "expire", "1", program="store") == 0
    assert one.notice() is None and one.again == "60; url=/"
    stop(service)
    admin.process.terminate()
    assert admin.process.wait(timeout=10) == 0
    assert rows() == [[1], [4], [6], [7], [8]]
    print(f"PASS release build under 16 MiB (peak {peak[1]} KiB)")
finally:
    for p in reversed(processes):
        if p.poll() is None:
            p.kill()
        p.wait()
