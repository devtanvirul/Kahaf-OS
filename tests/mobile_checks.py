"""The Rust half of the Android app against the packaged panel and against
strangers that imitate it. Started by "live_panel.sh app", which builds both.

The questions go through mobile/core/examples/ask.rs, which gives them to the
same function that the Java half calls.
"""
from concurrent.futures import ThreadPoolExecutor
import datetime
import hashlib
import json
import re
import shutil
import sqlite3
import ssl
import subprocess
import sys
import time

HOME, OTHER, OWN, FAR = "192.168.1.1", "192.168.1.66", "192.168.1.3", "192.168.1.4"
STRANGER = """
import http.server, ssl, sys
address, cert, key, authority, log = sys.argv[1:]
class Page(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    def answer(self):
        body = self.rfile.read(int(self.headers.get("Content-Length", 0)))
        with open(log, "ab") as out: out.write(self.requestline.encode() + b" " + body + b"\\n")
        file = open(authority, "rb").read() if authority != "-" and self.path == "/kahaf-ca.crt" else b"{}"
        self.send_response(200); self.send_header("Content-Length", str(len(file))); self.end_headers()
        self.wfile.write(file)
    do_GET = do_POST = answer
    def log_message(self, *args): pass
class Server(http.server.ThreadingHTTPServer):
    def handle_error(self, *args): pass
s = Server((address, 8443), Page)
context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
context.load_cert_chain(cert, key)
s.socket = context.wrap_socket(s.socket, server_side=True)
print("ready", flush=True)
s.serve_forever()
"""


def run(g):
    from live_checks import Reader
    build, admin, state = g["build"], g["admin"], g["state"]
    inside = ["nsenter", "-t", str(admin.pid), "-n"]
    seen = build / "strangers.log"
    seen.touch()

    def app(*parts):
        """One question from the owner's phone, which is on the owner's network."""
        r = subprocess.run([*inside, build / "ask"], input="\0".join(parts).encode(), capture_output=True, check=True, timeout=40)
        return r.stdout.decode().split("\0") if r.stdout else []

    def der(file):
        return ssl.PEM_cert_to_DER_cert(file.read_text())

    def serve(address, cert, key, authority="-"):
        p = g["background"](sys.executable, "-c", STRANGER, address, cert, key, authority, seen, stdout=subprocess.PIPE)
        assert p.stdout.readline() == b"ready\n"
        return p

    def panel(route, body=b"", method="POST", **headers):
        """As a browser of the owner asks. Status, headers and answer."""
        script = ("import http.client,json,ssl,sys\nq=json.load(sys.stdin)\n"
                  "c=http.client.HTTPSConnection('192.168.1.1',8443,timeout=15,context=ssl._create_unverified_context())\n"
                  "c.request(q['method'],q['route'],q['body'] or None,q['headers'])\nr=c.getresponse()\n"
                  "print(json.dumps([r.status,[list(h) for h in r.getheaders()],r.read().decode()]))")
        q = dict(method=method, route=route, body=body.decode(), headers={"Origin": f"https://{HOME}:8443", "Content-Type": "application/octet-stream", **headers})
        r = subprocess.run([*inside, sys.executable, "-I", "-c", script], input=json.dumps(q).encode(), capture_output=True, check=True, timeout=20)
        status, head, text = json.loads(r.stdout)
        return status, {k.lower(): v for k, v in head}, text

    for address in (OTHER, OWN, FAR):
        g["ip"]("addr", "add", address + "/24", "dev", "management")

    def shown(page):
        """The code as a person reads it, four rows of eight pairs."""
        return re.search("<code>(.*?)</code>", page)[1].replace("<br>", ":")

    # The first connection: compared by a person, then remembered.
    real = der(g["lab"] / "tls/server.crt")
    code = ":".join(f"{b:02X}" for b in hashlib.sha256(real).digest())
    answer, fresh = app("save", "", f"https://{HOME}:8443/", "")
    assert answer == "saved" and f"home={HOME}\n" in fresh and "leaf" not in fresh, fresh
    found = app("find", fresh, "")
    assert found[0] == "compare" and found[1] == HOME and bytes.fromhex(found[2]) == real and shown(found[4]) == code, found
    assert app("trusted", fresh, HOME, real.hex()) == []
    known = app("confirm", fresh, HOME, found[2], found[3])[0]
    assert app("find", known, "") == app("find", known, HOME) == ["at", HOME, "home"]
    assert app("trusted", known, HOME, real.hex()) == ["yes"] and app("trusted", known, OTHER, real.hex()) == []
    print("PASS first connection: the certificate of the panel is shown, compared and remembered for one address", flush=True)

    # The same address, another certificate with the same name inside.
    fake = build / "fake"
    fake.mkdir()
    shutil.copytree(g["lab"] / "tls", fake / "model")

    def certificate(name, address, by=None, dates=("20260101000000Z", "20491231000000Z")):
        key, cert = fake / f"{name}.key", fake / f"{name}.crt"
        args = ["openssl", "req", "-new", "-newkey", "ec", "-pkeyopt", "ec_paramgen_curve:prime256v1", "-nodes", "-keyout", key, "-subj", "/CN=Kahaf OS"]
        if by is None:
            subprocess.run([*args, "-x509", "-days", "2", "-addext", f"subjectAltName=IP:{address}", "-out", cert], check=True, capture_output=True)
        else:
            (fake / "ext").write_text(f"subjectAltName=IP:{address}\nextendedKeyUsage=serverAuth\nbasicConstraints=critical,CA:FALSE\n"
                                      "keyUsage=critical,digitalSignature\nauthorityKeyIdentifier=keyid\n")
            (fake / "ca.conf").write_text(f"[ca]\ndefault_ca=one\n[one]\ndatabase={fake}/index\nnew_certs_dir={fake}\nrand_serial=yes\n"
                                          "default_md=sha256\npolicy=any\n[any]\ncommonName=supplied\n")
            (fake / "index").write_text("")
            subprocess.run([*args, "-out", fake / "request"], check=True, capture_output=True)
            subprocess.run(["openssl", "ca", "-batch", "-notext", "-config", fake / "ca.conf", "-cert", by / "server.crt", "-keyfile", by / "server.key",
                            "-startdate", dates[0], "-enddate", dates[1], "-extfile", fake / "ext", "-in", fake / "request", "-out", cert], check=True, capture_output=True)
        return cert, key

    imitation = certificate("imitation", OTHER)
    serve(OTHER, *imitation)
    moved = known.replace(HOME, OTHER)  # Compared for this address, but another certificate.
    key = "0f" * 56
    asked = app("find", moved, OTHER)
    assert asked[0] == "compare" and "not the one you confirmed before" in asked[4], asked
    assert app("trusted", moved, OTHER, der(imitation[0]).hex()) == []
    before = seen.read_bytes()
    told = app("check", moved + f"key={key}\n", "", f"{OTHER}/24", "9")
    assert len(told) == 1 and seen.read_bytes() == before and key.encode() not in before, told
    print("PASS an imitation of the panel gets no page, no key and no trust", flush=True)

    # The owner's own authority: made by the packaged program, for two addresses.
    own = build / "own"
    for folder in (own, own / "remote"):
        subprocess.run(["mkdir", "-m", "700", folder], check=True)
        subprocess.run(["chown", f"{g['uid']}:{g['gid']}", folder], check=True)

    def make(*args):
        subprocess.run([build / "admin", *args], check=True, timeout=10, **g["user"])
    make("ca-init", own, OWN, "10.99.0.1")
    make("tls-init", own, OWN, own / "ca")
    serve(OWN, own / "tls/server.crt", own / "tls/server.key", own / "ca/server.crt")
    fresh = app("save", "", OWN, "")[1]
    found = app("find", fresh, "")
    authority = der(own / "ca/server.crt")
    code = ":".join(f"{b:02X}" for b in hashlib.sha256(authority).digest())
    assert found[0] == "compare" and bytes.fromhex(found[3]) == authority and shown(found[4]) == code, found
    vouched = app("confirm", fresh, OWN, found[2], found[3])[0]
    assert "leaf" not in vouched and app("find", vouched, "") == ["at", OWN, "home"]
    # A renewed certificate needs no new comparison.
    make("tls-init", own / "remote", OWN, own / "ca")
    ask = lambda file, address, settings=vouched: app("trusted", settings, address, der(file).hex())
    assert ask(own / "remote/tls/server.crt", OWN) == ["yes"]
    # What a thief of the key could make, old ones, and ones of another authority.
    away = app("save", vouched, OWN, OTHER)[1]
    assert ask(certificate("sound", OWN, by=own / "ca")[0], OWN) == ["yes"]
    assert ask(certificate("limits", OTHER, by=own / "ca")[0], OTHER, away) == []
    assert ask(certificate("wrong", "10.99.0.1", by=own / "ca")[0], OWN) == []
    assert ask(certificate("old", OWN, by=own / "ca", dates=("20250101000000Z", "20250201000000Z"))[0], OWN) == []
    assert ask(certificate("alone", OWN)[0], OWN) == []
    assert app("confirm", fresh, OWN, der(imitation[0]).hex(), authority.hex()) == []
    # An authority that signed something else is not even offered.
    serve(FAR, *certificate("far", FAR), own / "ca/server.crt")
    found = app("find", app("save", "", FAR, "")[1], "")
    assert found[0] == "compare" and found[3] == "", found
    print("PASS the owner's authority: renewals pass, its own limits, dates, addresses and other signers count", flush=True)

    # A customer whose last day of grace was yesterday, so that every number has something to count.
    with sqlite3.connect(state / "billing.db", timeout=10) as conn:
        fields = "op,basis,base,amount,months,until_day,anchor"
        yesterday, before = g["day"](1), g["day"](2)
        one = conn.execute("SELECT id,rev,request FROM ledger l WHERE until_day=? AND grace=6 AND rev=(SELECT max(rev) FROM ledger WHERE id=l.id)", (before,)).fetchone()
        conn.execute(f"INSERT INTO ledger(id,rev,request,day,{fields},grace,fee,credit,blocked,forced) SELECT id,rev+1,request+1,?,3,0,0,0,0,until_day,anchor,1,fee,credit,0,0 "
                     "FROM ledger WHERE id=? AND rev=?", (yesterday, *one[:2]))
    conn.close()

    # The key for the notifications.
    reader = Reader(g)
    reader.login()
    session, csrf = reader.ticket[:32].hex(), reader.ticket[32:].hex()
    cookie = {"Cookie": f"__Host-kahaf={session}", "X-Kahaf-CSRF": csrf}
    for wrong in ({}, {**cookie, "X-Kahaf-CSRF": "0" * 64}, {**cookie, "Cookie": f"__Host-kahaf={'0' * 64}"}):
        assert panel("/api/watch", b"01", **wrong)[0] == 403, wrong
    assert panel("/api/watch", b"02", **cookie)[0] == 400
    status, head, text = panel("/api/watch", b"01", **cookie)
    assert status == 200 and "set-cookie" not in head and head["cache-control"] == "no-store", (status, head)
    key = json.loads(text)["key"]
    ready = app("key", known, key)[0]
    assert app("key", known, key[:-1]) == app("key", known, key.upper()) == []
    status, head, text = panel("/api/alerts", key.encode())
    counts = json.loads(text)
    assert status == 200 and "set-cookie" not in head and set(counts) == {"day", "expired", "grace", "expiredNew", "graceNew", "line", "told", "toldAt", "marks"}, (status, head, text)
    # Counted here a second time from the records.
    today = datetime.datetime.now(datetime.timezone(datetime.timedelta(hours=6))).date()
    date = lambda v: datetime.date(v // 10000, v // 100 % 100, v % 100)

    def plan(row, day):
        end, grace, fee, blocked, forced = row
        if blocked or (not fee and not forced):
            return None
        late = (day - date(end)).days
        return "expired" if forced or (late > grace >= 0) else "grace" if late > 0 else None
    with sqlite3.connect(state / "billing.db") as conn:
        rows = conn.execute("SELECT until_day,grace,fee,blocked,forced FROM ledger l JOIN customer c USING(id) WHERE retired=0 "
                            "AND rev=(SELECT max(rev) FROM ledger WHERE id=l.id)").fetchall()
        devices = {v[0] for v in conn.execute("SELECT mac FROM device WHERE mac IS NOT NULL")}
        names = [v[0] for v in conn.execute("SELECT name FROM customer WHERE retired=0")]
    conn.close()
    now, past = [plan(r, today) for r in rows], [plan(r, today - datetime.timedelta(days=1)) for r in rows]
    want = {name: now.count(name) for name in ("expired", "grace")}
    want |= {name + "New": sum(a == name != b for a, b in zip(now, past)) for name in ("expired", "grace")}
    assert counts == counts | want | {"day": int(today.strftime("%Y%m%d")), "line": 2} and min(want.values()) > 0, (counts, want)
    assert len(counts["marks"]) == 2, counts  # crowd() lets two devices in that belong to nobody.
    assert not any(name in text for name in names) and not any(mac.lower() in text.lower() for mac in devices | {"02FF00000001"}), text
    print(f"PASS alerts: {want['expired']} expired, {want['grace']} in grace and 2 unknown devices, as in the records, no name or MAC address", flush=True)

    # Neither the key nor the question touches the session, and neither is one.
    assert reader.ask(74, b"\1")[0] == 0
    stay = reader.ask(74, b"\1")[1:].hex()
    assert panel("/api/alerts", stay.encode())[0] == 403, "a key of a trusted device is no alert key"
    assert panel("/api/resume", b"01", Cookie=f"__Secure-kahaf-stay={key}")[0] == 403, "an alert key opens no session"
    for at in (0, 15, 16, 47, 48, 111):
        assert panel("/api/alerts", (key[:at] + ("0" if key[at] != "0" else "1") + key[at + 1:]).encode())[0] == 403, at
    for body in (b"", key[:-2].encode(), key.encode() + b"00", key[:-1].encode() + b"g"):
        assert panel("/api/alerts", body)[0] == 400, body
    assert panel("/api/alerts", key.encode(), Origin="https://evil.example")[0] == 400
    assert panel("/api/alerts", method="GET")[0] == 400
    print("PASS keys: changed, short and exchanged ones are refused, the session of the owner stays", flush=True)

    # What the phone makes of it.
    nets = f"{HOME[:-1]}50/24"
    first = app("check", ready, "", nets, "9")
    assert first[1:3] == ["customers", "1 customer expired today"] and len(first) == 4, first
    assert len(app("check", ready, first[0], nets, "9")) == 1
    assert len(app("check", ready, "", nets, "3")) == 1, "not at night"
    assert app("check", ready, first[0], "10.0.0.7/24", "9") == [first[0]], "no way to the router is no news"
    gone = app("check", ready.replace(HOME, "192.168.1.99"), first[0], nets, "9")
    assert len(gone) == 1 and "silent=1" in gone[0], gone
    gone = app("check", ready.replace(HOME, "192.168.1.99"), gone[0], nets, "9")
    assert gone[1:3] == ["router", "Router does not answer"], gone
    g["device"](g["clients"], 203, "02:ff:00:00:00:03", "Visitor")
    subprocess.run(["nsenter", "-t", str(g["clients"].pid), "-n", "ping", "-c", "2", "-I", "d203", "10.66.0.1"], check=True, stdout=subprocess.DEVNULL, timeout=10)
    third = app("check", ready, first[0], nets, "9")
    assert third[1:3] == ["devices", "New device on the customer network"] and len(third) == 4, third
    assert len(app("check", ready, third[0], nets, "9")) == 1
    print("PASS notifications: customers once, not at night, a silent router at the second time, a new device once", flush=True)

    # Many at once, and the packet forms that the listener never sends.
    with ThreadPoolExecutor(8) as pool:
        assert {r[0] for r in pool.map(lambda _: panel("/api/alerts", key.encode()), range(24))} == {200}
    ticket, reader.ticket = reader.ticket, b""
    raw = bytes.fromhex(key)
    assert reader.ask(81, raw)[0] == 0 and len(reader.ask(81, raw)) == 144
    assert reader.ask(81, raw[:-1]) == reader.ask(81, raw + b"\0") == reader.ask(80, ticket) == reader.ask(80, ticket + b"\2") == b"\4"
    assert reader.ask(80, bytes(64) + b"\1") == b"\2" and reader.ask(81, bytes(56)) == b"\2"

    def restart(password, between=lambda: None):
        writer = next(p for p in g["processes"] if p.poll() is None and str(p.args[0]).endswith("/billing"))
        writer.terminate()
        writer.wait(10)
        between()
        g["background"](build / "billing", "service", state, g["runtime"], "management", "customer", "-", **g["user"])
        time.sleep(.5)
        g["until"](lambda: reader.ask(1, password.encode())[0] == 0, "the writer after a restart")

    # After a restart the router has no date yet, so there is no news about plans.
    clock = build / "clock-test"
    kept = clock.read_text()
    restart(g["password"], lambda: clock.write_text("64\n"))
    assert reader.ask(81, raw)[0] not in (0, 2) and reader.ask(81, bytes(56)) == b"\2"
    assert panel("/api/alerts", key.encode())[0] not in (200, 400, 403)
    assert app("check", ready, first[0], nets, "9") == [first[0]]
    clock.write_text(kept)
    assert panel("/api/alerts", key.encode())[0] == 200, "the key outlives a restart"
    print("PASS alert protocol: exact lengths, many at once, silent without a trusted clock", flush=True)

    # A new password ends every key.
    other = "another synthetic password"
    restart(other, lambda: subprocess.run([build / "admin", "recover", state], input=other.encode(), check=True, timeout=20, **g["user"]))
    assert panel("/api/alerts", key.encode())[0] == 403
    refused = app("check", ready, first[0], nets, "9")
    assert len(refused) == 1 and "refused=1" in refused[0], refused
    print("PASS a new panel password ends the key, and the app says so in its settings", flush=True)
