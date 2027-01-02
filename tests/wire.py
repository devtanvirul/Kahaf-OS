"""One TLS connection for many requests, and the reads that answer several questions at once.

Runs inside the management namespace of tests/billing_panel.py: wire.py STEP ORIGIN PASSWORD_FILE
"""
import http.client
import json
from pathlib import Path
import ssl
import sys
import time
from urllib.parse import urlsplit

step, origin, secret = sys.argv[1:4]
where = urlsplit(origin)
context = ssl.create_default_context()
context.check_hostname, context.verify_mode = False, ssl.CERT_NONE
keep = {"Connection": "keep-alive"}


def connect():
    line = http.client.HTTPSConnection(where.hostname, where.port, context=context, timeout=10)
    line.connect()
    return line


def ask(line, route, body, status=200, headers=None):
    """The answer, and whether the router keeps this connection."""
    line.request("POST", "/api/" + route, body, {"Host": where.netloc, "Origin": origin, "Content-Type": "application/octet-stream",
                                                 **keep, **signed, **(headers or {})})
    reply = line.getresponse()
    size, data = reply.getheader("Content-Length"), reply.read()
    assert reply.status == status, (route, body, reply.status, data[:200])
    assert size is not None and int(size) == len(data)
    return json.loads(data) if data else None, reply.getheader("Connection"), reply.getheader("Set-Cookie")


signed = {}
line = connect()
place = line.sock.getsockname()
answer, link, cookie = ask(line, "login", Path(secret).read_text())
assert link == "keep-alive"
signed = {"Cookie": cookie.split(";")[0], "X-Kahaf-CSRF": answer["csrf"]}


def one_connection():
    """A page and its data over the connection of the sign-in."""
    for path in ("/", "/app.js", "/style.css"):
        line.request("GET", path, headers={"Host": where.netloc, **keep})
        reply = line.getresponse()
        assert reply.status == 200 and len(reply.read()) == int(reply.getheader("Content-Length"))
        assert reply.getheader("Connection") == "keep-alive" and reply.getheader("Strict-Transport-Security") is None
        mark = reply.getheader("ETag")
    line.request("GET", path, headers={"Host": where.netloc, "If-None-Match": mark, **keep})
    reply = line.getresponse()
    assert (reply.status, reply.read(), reply.getheader("Connection")) == (304, b"", "keep-alive")
    # The pictures and fonts, as they lie in the source, over the same connection.
    look = sorted((Path(__file__).parents[1] / "host/look").glob("*.w*"))
    assert len(look) == 11
    for file in look:
        line.request("GET", "/look/" + file.name, headers={"Host": where.netloc, **keep})
        reply = line.getresponse()
        assert reply.status == 200 and reply.read() == file.read_bytes(), file.name
        assert reply.getheader("Content-Type") == ("image/webp" if file.suffix == ".webp" else "font/woff2")
        assert "immutable" in reply.getheader("Cache-Control") and reply.getheader("Content-Encoding") is None
        assert reply.getheader("Connection") == "keep-alive"
    assert ask(line, "customers", "0")[1] == "keep-alive"
    # A refusal by the session check says so and stays. A malformed request ends it.
    assert ask(line, "customers", "0", 403, {"X-Kahaf-CSRF": "0" * 64})[1] == "keep-alive"
    assert line.sock.getsockname() == place
    # Everybody who does not ask for more gets one answer, as before.
    for more in ({"Connection": "close"}, {"Connection": "upgrade"}, {"Connection": "keep-alive, x"}):
        other = connect()
        assert ask(other, "customers", "0", 200, more)[1] == "close"
        other.close()
    raw = connect().sock
    raw.sendall(f"GET / HTTP/1.1\r\nHost: {where.netloc}\r\n\r\n".encode())
    whole = b""
    while part := raw.recv(65536):
        whole += part
    assert b"\r\nConnection: close\r\n" in whole and whole.startswith(b"HTTP/1.1 200")
    for bad in ("GET / HTTP/1.1\r\nHost: other\r\nConnection: keep-alive\r\n\r\n",
                f"GET /none HTTP/1.1\r\nHost: {where.netloc}\r\nConnection: keep-alive\r\n\r\n",
                *(f"GET /look/{name} HTTP/1.1\r\nHost: {where.netloc}\r\n\r\n" for name in ("", "none.webp", "../app.js", "OFL.txt", "sat.webp?a")),
                f"GET / HTTP/1.1\r\nHost: {where.netloc}\r\nConnection: keep-alive\r\nConnection: close\r\n\r\n",
                # The second request of a pair in one piece is refused, never guessed at.
                f"GET / HTTP/1.1\r\nHost: {where.netloc}\r\nConnection: keep-alive\r\n\r\nGET / HTTP/1.1\r\n\r\n"):
        raw = connect().sock
        raw.sendall(bad.encode())
        whole = b""
        while part := raw.recv(65536):
            whole += part
        assert whole.startswith(b"HTTP/1.1 400") and b"\r\nConnection: close\r\n" in whole, whole[:80]
    # More browsers than places: whoever waited longest makes room, quickly.
    spare = []
    for _ in range(12):
        began = time.monotonic()
        spare.append(connect())
        ask(spare[-1], "customers", "0")
        assert time.monotonic() - began < 3
    alive = 0
    for one in spare:
        one.sock.settimeout(.2)
        try:
            alive += one.sock.recv(1) != b""
        except TimeoutError:
            alive += 1
        except OSError:
            pass
    assert 6 <= alive <= 8, alive
    # Nobody asks: the router closes by itself.
    began, one = time.monotonic(), spare[-1]
    one.sock.settimeout(30)
    assert one.sock.recv(1) == b"" and 15 < time.monotonic() - began < 25
    print("PASS one TLS connection for many requests, room for a new one, the idle end, and one answer without the wish")


def rows():
    """Twelve customers in one answer are the same as twelve answers."""
    global line
    line = connect()  # The test before this one waited until the router closed.
    single, after = [], "0"
    while row := ask(line, "customers", after)[0]:
        single.append(row)
        after = row["id"]
        if len(single) == 60:
            break
    many, after, end = [], "0", False
    while len(many) < 60 and not end:
        part = ask(line, "customer-rows", after)[0]
        assert part["end"] or 1 <= len(part["rows"]) <= 12
        many, end = many + part["rows"], part["end"]
        after = many[-1]["id"]
    assert len(single) == 60 and many[:60] == single
    last = ask(line, "customer-rows", "9223372036854775807")[0]
    assert last == {"rows": [], "end": True}
    ids = [single[i]["id"] for i in (5, 0, 59)]
    assert ask(line, "customer-rows", "=" + ",".join([*ids, "900000001"]))[0]["rows"] == [single[5], single[0], single[59], None]
    for bad in ("=", "=1,", "=,1", "=0", "=1,x", "a", "1,2", "-1", "=" + ",".join(["1"] * 13), "9223372036854775808"):
        ask(line, "customer-rows", bad, 400)
    assert ask(connect(), "customer-rows", "1" * 300, 400)[1] == "close"
    # Balances of ninety accounts in one answer are the five parts of before.
    frames = ask(line, "dues-pages", "0" * 16)[0]["frames"]
    after = "0" * 16
    for part in frames:
        whole = ask(line, "dues", after)[0]["frame"]
        assert whole.startswith(part) and not whole[len(part):].strip("0"), (len(part), len(whole))
        after = part[28 + 424 * (int(part[:2], 16) - 1):][:16]
    assert len(frames) == 5 and all(part[2:4] == "01" for part in frames)
    for bad in ("0" * 15, "0" * 18, "z" * 16):
        ask(line, "dues-pages", bad, 400)
    for route, body in (("customer-rows", "0"), ("customer-rows", "=1"), ("dues-pages", "0" * 16), ("usage-chart", "chart,0,0,1,0,")):
        ask(line, route, body, 403, {"X-Kahaf-CSRF": "0" * 64})
        ask(line, route, body, 403, {"Cookie": ""})
    print("PASS customers and balances in groups: the same records, chosen ones, broken questions, session")


def chart():
    """A whole chart is the parts that the browser joined before."""
    for query in ("chart,0,0,0,0,", "chart,0,0,1,0,", "chart,0,0,2,0,", "chart,0,0,3,0,", "chart,1,0,2,0,", "chart,0,0,1,1,"):
        whole = ask(line, "usage-chart", query)[0]
        parts, token = [], ""
        while True:
            part = ask(line, "usage", query + token)[0]
            parts += part["rows"]
            token = part["next"]
            if not token:
                break
        assert whole == {"summary": part["summary"], "rows": parts, "next": ""}, query
    for bad in ("chart,0,0,9,0,", "chart,0,0,1,0", "devices,1,0,1,0,", "x"):
        ask(line, "usage-chart", bad, 400)
    print("PASS a whole chart in one answer: every period, one customer, broken questions")


for part in {"rows": (one_connection, rows), "chart": (chart,)}[step]:
    part()
if step == "chart":
    ask(line, "logout", "-")
    ask(line, "customer-rows", "0", 403)
