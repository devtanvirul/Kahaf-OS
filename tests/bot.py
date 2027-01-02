"""The Telegram bot against the packaged billing worker.

Runs as root in an empty network namespace. The worker and the bot run as an
unprivileged user. A small server answers like Telegram and is as strict: HTML
tags, sizes, styles and buttons that no longer exist. All records are made up.
"""
from datetime import datetime, timedelta, timezone
from html.parser import HTMLParser
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import os
from pathlib import Path
import re
import secrets
import socket
import sqlite3
import ssl
import subprocess
import sys
import threading
import time

build, uid, gid, mode = Path(sys.argv[1]), int(sys.argv[2]) or 65534, int(sys.argv[3]) or 65534, sys.argv[5]
if socket.if_nameindex() != [(1, "lo")] or os.readlink("/proc/self/ns/net") == sys.argv[4]:
    raise RuntimeError("Expected an empty disposable network namespace")
lab, home = build / "lab", build / "home"
home.mkdir()
for path in (lab, home):
    os.chown(path, uid, gid)
state, runtime = lab / "state", lab / "run"
control, log = runtime / "control.sock", build / "bot.log"
user = dict(user=uid, group=gid, extra_groups=[], env={**os.environ, "HOME": str(home), "TZ": "BDT-6", "ASAN_OPTIONS": "detect_leaks=1"})
password = secrets.token_hex(16)
TOKEN, OTHER = "123456789:" + "A" * 35, "987654321:" + "B" * 35
OWNER, STRANGER = 5550001, 5550002
today = (datetime.now(timezone.utc) + timedelta(hours=6)).date()
MACS = {"free": "02:AB:DD:00:00:01", "phone": "02:AB:DD:00:00:02", "nameless": "02:AB:DD:00:00:03", "taken": "02:AB:CD:00:01:01"}


def run(*args, **kw):
    return subprocess.run(args, timeout=60, check=True, **user, **kw)


def ask(frame):
    code = ("import socket,sys\ns=socket.socket(socket.AF_UNIX,socket.SOCK_SEQPACKET)\ns.settimeout(20)\n"
            "s.connect(sys.argv[1])\ns.sendall(bytes.fromhex(sys.stdin.read()))\nprint(s.recv(8192).hex())")
    out = subprocess.run([sys.executable, "-c", code, control], input=frame.hex().encode(), capture_output=True, timeout=30, **user)
    return bytes.fromhex(out.stdout.decode()) if not out.returncode else None


def until(check, what, seconds=20):
    end = time.monotonic() + seconds
    while not (value := check()):
        if time.monotonic() > end:
            raise AssertionError("Timed out: " + what + "\n" + log.read_text()[-3000:])
        time.sleep(.02)
    return value


class Marks(HTMLParser):
    """Only what Telegram allows, and every tag closed."""
    def __init__(self, text):
        super().__init__(convert_charrefs=True)
        self.open, self.text = [], ""
        self.feed(text)
        self.close()
        assert not self.open, text

    def handle_starttag(self, tag, attrs):
        assert tag == "b" and not attrs, tag
        self.open.append(tag)

    def handle_endtag(self, tag):
        assert self.open.pop() == tag

    def handle_data(self, data):
        self.text += data


class Telegram:
    def __init__(self):
        self.lock = threading.Condition()
        self.updates, self.number, self.messages, self.count = [], 1000, {}, 0
        self.answered, self.calls, self.last = set(), [], None
        self.fail, self.tokens = [], {TOKEN: "kahaf_test_bot", OTHER: "second_bot"}

    def push(self, **what):
        with self.lock:
            self.number += 1
            self.updates.append({"update_id": self.number, **what})
            self.lock.notify_all()

    def take(self, method, data):
        """One request. Returns status and body."""
        bad = lambda text, code=400: (code, {"ok": False, "error_code": code, "description": text})
        with self.lock:
            self.calls.append((method, data))
            if self.fail:
                return self.fail.pop(0)
            if method == "getMe":
                return 200, {"ok": True, "result": {"id": 1, "is_bot": True, "username": self.name}}
            if method in ("deleteWebhook", "setMyCommands"):
                return 200, {"ok": True, "result": True}
            if method == "getUpdates":
                assert data["limit"] == 1 and data["allowed_updates"] == ["message", "callback_query"]
                end = time.monotonic() + min(data["timeout"], 25)
                while True:
                    self.updates = [u for u in self.updates if u["update_id"] >= data["offset"]]
                    left = end - time.monotonic()
                    if self.updates or left <= 0:
                        return 200, {"ok": True, "result": self.updates[:1]}
                    self.lock.wait(min(left, .5))
            if method == "answerCallbackQuery":
                self.answered.add(data["callback_query_id"])
                return 200, {"ok": True, "result": True}
            if method == "deleteMessage":
                return (200, {"ok": True, "result": True}) if self.messages.pop(data["message_id"], None) else bad("Bad Request: message to delete not found")
            assert method in ("sendMessage", "editMessageText") and data["parse_mode"] == "HTML", method
            assert set(data) <= {"chat_id", "message_id", "disable_notification", "parse_mode", "text", "reply_markup", "link_preview_options"}
            plain = Marks(data["text"]).text
            assert plain.strip() and len(plain) <= 4096, len(plain)
            keys = data["reply_markup"]["inline_keyboard"]
            assert all(row and len(row) <= 8 for row in keys) and sum(map(len, keys)) <= 100, keys
            for one in (one for row in keys for one in row):
                assert one["text"].strip() and 1 <= len(one["callback_data"].encode()) <= 64, one
                assert set(one) <= {"text", "callback_data", "style"} and one.get("style", "primary") in ("primary", "success", "danger"), one
            shown = (data["chat_id"], plain, keys)
            if method == "sendMessage":
                self.count += 1
                self.messages[self.count] = shown
                self.last = self.count
                self.lock.notify_all()
                return 200, {"ok": True, "result": {"message_id": self.count, "text": plain}}
            old = self.messages.get(data["message_id"])
            if not old:
                return bad("Bad Request: message to edit not found")
            if old == shown:
                return bad("Bad Request: message is not modified: specified new message content and reply markup are exactly the same")
            self.messages[data["message_id"]] = shown
            self.last = data["message_id"]
            return 200, {"ok": True, "result": {"message_id": data["message_id"]}}


telegram = Telegram()


class Handler(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    disable_nagle_algorithm = True
    wbufsize = -1

    def log_message(self, *args):
        pass

    def do_POST(self):
        data = json.loads(self.rfile.read(int(self.headers["Content-Length"])).decode())
        token, method = re.fullmatch(r"/bot([^/]+)/(\w+)", self.path).groups()
        assert self.headers["Host"] == "localhost" and self.headers["Content-Type"] == "application/json"
        if token not in telegram.tokens:
            status, reply = 401, {"ok": False, "error_code": 401, "description": "Unauthorized"}
        else:
            telegram.name = telegram.tokens[token]
            try:
                status, reply = telegram.take(method, data)
            except Exception as error:
                problems.append(repr(error) + " " + json.dumps(data, ensure_ascii=False)[:2000])
                status, reply = 500, {"ok": False}
        body = json.dumps(reply).encode()
        try:
            self.send_response(status)
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)
        except OSError:
            self.close_connection = True


problems = []


class Server(ThreadingHTTPServer):
    def handle_error(self, request, address):
        if not isinstance(sys.exc_info()[1], OSError):   # a refused certificate is one
            problems.append(repr(sys.exc_info()[1]))


def serve(name):
    server = Server(("127.0.0.1", 8444), Handler)
    server.daemon_threads = True
    ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    ctx.load_cert_chain(build / (name + ".crt"), build / (name + ".key"))
    # The handshake belongs in the thread of the request, or one stuck client stops everybody.
    server.socket = ctx.wrap_socket(server.socket, server_side=True, do_handshake_on_connect=False)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    return server


class Chat:
    """The phone of the owner: presses what is on the screen, by its words."""
    serial = 0

    @property
    def text(self):
        return telegram.messages[telegram.last][1]

    @property
    def keys(self):
        return [one for row in telegram.messages[telegram.last][2] for one in row]

    def labels(self):
        return [one["text"] for one in self.keys]

    def show(self, what):
        if mode == "serve":
            print("\n" + "=" * 60 + "\n>> " + what + "\n" + self.text)
            for row in telegram.messages[telegram.last][2]:
                print("   " + "  ".join("[" + {"success": "+", "danger": "!", "primary": "*"}.get(one.get("style"), "") + one["text"] + "]" for one in row))

    def data(self, label):
        found = [one["callback_data"] for one in self.keys if one["text"] == label] or [one["callback_data"] for one in self.keys if one["text"].startswith(label)]
        assert found, (label, self.labels(), self.text)
        return found[0]

    def press(self, label, data=None, account=OWNER, message=None):
        data = data or self.data(label)
        Chat.serial += 1
        id = str(4000000000000000000 + Chat.serial)
        telegram.push(callback_query={"id": id, "from": {"id": account, "is_bot": False, "first_name": "Owner"}, "chat_instance": "1", "data": data,
                                      "message": {"message_id": message or telegram.last, "date": 0, "chat": {"id": account, "type": "private"}}})
        if account == OWNER:
            until(lambda: id in telegram.answered, "the answer to " + label)
            self.checked(label)
            return self.text
        return ""

    def write(self, text, account=OWNER, wait=True, kind="private", chat=None, **extra):
        before = telegram.count
        message = {"message_id": 9000000 + Chat.serial, "date": 0, "from": {"id": account, "is_bot": False, "first_name": "Tanvir <b>"},
                   "chat": {"id": chat or account, "type": kind}, **({"text": text} if text is not None else {}), **extra}
        telegram.push(message=message)
        if wait:
            until(lambda: telegram.count > before, "the answer to " + str(text))
            idle()
            self.checked(str(text))
            # One menu stays, not one for every line that was typed.
            assert len(telegram.messages) == 1, telegram.messages
            return self.text
        return ""

    def checked(self, what):
        assert not problems, problems
        self.show(what)


def idle():
    """The bot asks for the next message, so it has finished the last one."""
    def waits():
        with telegram.lock:
            return telegram.calls and telegram.calls[-1][0] == "getUpdates" and not telegram.updates
    until(waits, "the bot to wait")


chat = Chat()


def has(*words):
    for word in words:
        assert word in chat.text, (word, chat.text)


def lacks(*words):
    for word in words:
        assert word not in chat.text, (word, chat.text)


def day(text):
    return "%02d/%02d/%04d" % (text.day, text.month, text.year)


def row(id):
    with sqlite3.connect((state / "billing.db").as_uri() + "?mode=ro", uri=True) as conn:
        return dict(zip(("rev", "op", "amount", "fee", "credit", "end", "grace", "blocked", "forced"), conn.execute(
            "SELECT rev,op,amount,fee,credit,until_day,grace,blocked,forced FROM ledger WHERE id=? ORDER BY rev DESC LIMIT 1", (id,)).fetchone()))


def login():
    reply = ask(b"\x01\x01" + password.encode())
    assert reply[0] == 0
    return reply[1:]


def about():
    """What the System page of the panel shows."""
    r = ask(b"\x01\x58" + ticket + b"\1")
    assert r[0] == 0 and len(r) == 110
    return dict(token=r[1], account=r[2], mode=r[3], code=r[4:10].rstrip(b"\0").decode(), left=int.from_bytes(r[10:12], "big"),
                bot=r[12:45].rstrip(b"\0").decode(), name=r[45:].rstrip(b"\0").decode())


def spawn():
    return subprocess.Popen([build / "bot", state, runtime], stdin=subprocess.DEVNULL, stdout=open(log, "a"), stderr=subprocess.STDOUT, **user)


def ip(*args):
    subprocess.run(["ip", *args], check=True, timeout=5)


def here(name, host):
    ip("neigh", "replace", "10.66.0." + str(host), "lladdr", MACS[name].lower(), "dev", "customer", "nud", "reachable")


def setup():
    ip("link", "set", "lo", "up")
    ip("link", "add", "customer", "type", "veth", "peer", "name", "far")
    ip("link", "set", "far", "up")
    ip("addr", "add", "10.66.0.1/23", "dev", "customer")
    ip("link", "set", "customer", "up")
    Path("/proc/sys/net/ipv4/neigh/customer/base_reachable_time_ms").write_text("86400000")
    run("mkdir", "-m", "700", runtime)
    run(build / "admin", "bootstrap", lab, input=password.encode())
    run(build / "customers", state / "billing.db", "40")
    run(build / "fill", state, "18300000000", "142600000000")
    here("free", 21)
    here("nameless", 22)
    here("taken", 23)
    (build / "leases").write_text("".join(f"{int(time.time()) + 3000} {MACS[name].lower()} 10.66.0.{host} {called} *\n"
                                          for name, host, called in (("free", 21, "Galaxy-A15"), ("taken", 23, "Redmi-12"))))


def linking():
    """The token, wrong servers, the code, strangers."""
    assert about() == dict(token=0, account=0, mode=1, code="", left=0, bot="", name="")
    for wrong in ("", "abc", "12345:short", TOKEN + "/x", TOKEN + " ", "1" * 79):
        assert ask(b"\x01\x59" + ticket + wrong.encode().ljust(80, b"\0")) == b"\4", wrong
    assert ask(b"\x01\x5a" + ticket + b"\1") == b"\4" and ask(b"\x01\x59" + bytes(64) + TOKEN.encode().ljust(80, b"\0")) == b"\2"
    for name in ("strange", "other"):
        server = serve(name)
        assert ask(b"\x01\x59" + ticket + TOKEN.encode().ljust(80, b"\0")) == b"\0\1"
        until(lambda: about()["mode"] == 5, "a server with the certificate " + name + " is refused")
        assert not telegram.calls
        server.shutdown()
        server.server_close()
    serve("roots")
    assert ask(b"\x01\x59" + ticket + ("1" * 9 + ":" + "C" * 35).encode().ljust(80, b"\0")) == b"\0\1"
    until(lambda: about()["mode"] == 4, "a token that Telegram does not know")
    assert ask(b"\x01\x59" + ticket + TOKEN.encode().ljust(80, b"\0")) == b"\0\1"
    until(lambda: about()["mode"] == 3, "the bot")
    now = about()
    assert now["bot"] == "kahaf_test_bot" and not now["account"] and re.fullmatch(r"\d{6}", now["code"]) and 590 <= now["left"] <= 600, now
    file = state / "telegram.bot"
    assert file.stat().st_mode & 0o777 == 0o600 and file.stat().st_uid == uid and TOKEN.encode() in file.read_bytes()
    # A group, a channel post, another bot and a pressed button never link anybody.
    chat.write(now["code"], account=STRANGER, kind="group", chat=-100, wait=False)
    telegram.push(callback_query={"id": "7", "from": {"id": STRANGER, "is_bot": False}, "data": "h", "message": {"message_id": 1, "chat": {"id": STRANGER, "type": "private"}}})
    telegram.push(message={"message_id": 3, "from": {"id": STRANGER, "is_bot": True}, "chat": {"id": STRANGER, "type": "private"}, "text": now["code"]})
    telegram.push(channel_post={"message_id": 3, "chat": {"id": STRANGER, "type": "channel"}, "text": now["code"]})
    idle()
    assert not telegram.messages and not about()["account"]
    assert "6 digits" in chat.write("/start")
    wrong = "%06d" % ((int(now["code"]) + 1) % 1000000)
    for _ in range(4):
        assert "not right" in chat.write(wrong)
    # A fifth wrong one ends the code, and the right one is too late.
    chat.write(wrong)
    assert not about()["code"]
    before = telegram.count
    chat.write(now["code"], wait=False)
    idle()
    assert telegram.count == before and not about()["account"]
    assert ask(b"\x01\x5a" + ticket + b"\1") == b"\0\1"
    code = until(lambda: about()["code"], "a new code")
    idle()
    bengali = "".join(chr(0x9e6 + int(c)) for c in code)
    assert "Linked" in chat.write(bengali[:3] + " " + bengali[3:])
    now = about()
    assert now["account"] == 1 and now["name"] == "Tanvir <b>" and not now["code"] and now["mode"] == 3, now
    before = telegram.count
    for text in ("/start", code, "Rahim"):
        chat.write(text, account=STRANGER, wait=False)
    chat.press("x", data="c:1", account=STRANGER)
    idle()
    assert telegram.count == before and len(telegram.messages) == 1
    print("PASS bot: the token stays private, a wrong certificate stops it, one account by code, strangers get no answer")


def lists():
    chat.press("Open menu")
    has("Kahaf OS", "39 customers")
    due = int(re.search(r"(\d+) due", chat.text)[1])
    assert "Due · %d" % due in chat.labels() and due >= 3
    chat.press("All customers")
    has("39 customers", "page 1 of 5")
    chat.press("Next ›")
    has("page 2 of 5")
    chat.press("‹ Previous")
    chat.press("Karim Ahmed · KH-001")
    chat.press("‹ Back")
    has("page 1 of 5")
    chat.press("‹ Back")
    chat.press("Due")
    has("%d customer" % due)
    assert any("৳" in one for one in chat.labels())
    chat.write("KH-০০২")
    has("KH-002", "Nusrat")
    chat.press("‹ Back")
    for text, found in (("kh 3", "KH-003"), ("#4", "KH-004"), ("01711000685", "KH-005"), ("আব্দুর imran", "KH-019")):
        chat.write(text)
        has(found, "Status")
    chat.write("rahim")
    has("Search", "customers")
    chat.write("no such <name> & more")
    has("Nobody has", "<name> & more")
    chat.write("KH-23")   # closed
    has("Nobody has")
    chat.write(None, photo=[{"file_id": "x"}])
    has("Only text works here")
    for one in ("c:999", "c:23", "c:99999999999999999999", "zz:1", "p:7", "l:9:1", "d:1:99", "y:1:9999", "z:1:1", "rr:1:999", "g:999:1:1", "%s", "~", "~1", "~1:", "~999:ok", ":::", "\"\\"):
        chat.press("a made-up button " + one, data=one)
    print("PASS bot: lists, search by name, phone and number, buttons that do not fit")


def grace_customer():
    chat.write("KH-010")
    has("Due, still online", "Due today")
    old = row(10)
    due = int(re.search(r"Due today: ৳([\d,]+)", chat.text)[1].replace(",", ""))
    assert due > old["fee"]
    chat.press("Pay ৳")
    has("Pay · ", "Amount: ৳%s" % format(due, ","), "overdue days", "Method: Cash", "New expiry")
    stale = chat.data("Confirm")
    chat.press("bKash")
    chat.press("Reference")
    has("Type the reference now")
    chat.write("TRX <1>, x")
    has("Reference: TRX <1>, x", "Method: bKash")
    chat.press("3")
    has("3 months")
    chat.write("১০০")
    has("Amount: ৳100", "Not enough for a month", "৳%d more is needed" % (due - 100))
    chat.press("Without overdue days")
    chat.press("1 month")
    has("Amount: ৳%s (1 month)" % format(old["fee"], ","))
    chat.press("✓ Without overdue days")
    has("Amount: ৳%s" % format(due, ","))
    assert row(10) == old
    # The button of what was on the screen before the last changes.
    chat.press("too fast", data=stale)
    has("changed just before you pressed", "Amount: ৳%s" % format(due, ","))
    assert row(10) == old
    pressed = chat.data("Confirm ৳%s" % format(due, ","))
    chat.press("Confirm ৳%s" % format(due, ","))
    has("Payment saved", "KH-010", "Receipt")
    new = row(10)
    assert new["op"] == 1 and new["amount"] == due and new["rev"] == old["rev"] + 1 and not new["credit"]
    # A second tap leaves the receipt on the screen, and nothing happens twice.
    chat.press("again", data=pressed)
    has("Payment saved")
    chat.press("menu", data="h")
    chat.press("older", data="~1:ok:0")
    has("nothing was changed")
    assert row(10) == new
    chat.write("kh10")
    has("Status: Active")
    chat.press("Payment history")
    has("#%d" % new["rev"], "bKash · TRX <1>, x")
    chat.press("Correct #")
    has("Correct #%d" % new["rev"], "Method: bKash")
    chat.write(str(due + 200))
    chat.press("Confirm")
    has("Payment corrected", "Credit: ৳200")
    assert row(10)["op"] == 2 and row(10)["credit"] == 200
    chat.press("Open customer")
    chat.press("Payment history")
    has("TRX <1>, x · replaced")
    chat.press("Reverse #")
    has("Takes back: ৳%s" % format(due + 200, ","))
    chat.press("Reverse ৳")
    has("Payment reversed")
    assert row(10)["op"] == 3 and row(10)["end"] == old["end"]
    chat.press("Open customer")
    chat.press("Payment history")
    has("Reversed #", "x · reversed")
    assert not [one for one in chat.labels() if one.startswith(("Correct", "Reverse"))]
    print("PASS bot: pay by months and by amount, method, reference, overdue days, correct, reverse, never twice")


def next_month():
    chat.write("KH-011")
    chat.press("Pay next month")
    has("Internet until", "Due now", "1 month")
    old = row(11)
    chat.press("‹ Back")
    chat.press("Pay next month")
    chosen = today + timedelta(days=45)
    chat.write("%d/%d/%d" % (chosen.day, chosen.month, chosen.year))
    has("Internet until: " + day(chosen), "From ")
    chat.write("1/1/2020")
    has("Choose a day from today")
    chat.write(day(chosen))
    assert row(11) == old
    chat.press("Confirm")
    has("Saved", "Internet until " + day(chosen))
    assert row(11)["grace"] >= 10000
    chat.press("Open customer")
    has("Pays next month", "Due now: ৳%d (1 month)" % old["fee"], "Internet until: " + day(chosen))
    chat.press("Pay ৳")
    has("Amount: ৳%d (1 month)" % old["fee"])
    lacks("overdue")
    chat.write("100")
    has("Still due: ৳%d" % (old["fee"] - 100), "Turns off after: " + day(chosen))
    chat.press("‹ Back")
    chat.press("Pay next month")
    has("the day that is set now")
    chat.press("Turn off now")
    has("goes off now")
    chat.press("‹ Back")
    chat.press("Usual grace days")
    has("Usual grace days", "overdue days")
    chat.press("Confirm")
    has("Back to the usual grace days")
    assert row(11)["grace"] == old["grace"]
    print("PASS bot: pay next month, another day, back to the usual days")


def money_in():
    claims = b"KPC\1"
    for owner, amount in ((9, 2000), (26, 50)):
        claims += owner.to_bytes(8, "big") + row(owner)["rev"].to_bytes(8, "big") + amount.to_bytes(8, "big") + (int(time.time()) - 60).to_bytes(8, "big")
        claims += int(today.strftime("%Y%m%d")).to_bytes(4, "big") + b"\1\0" + bytes(4) + "সালমা <x>".encode().ljust(120, b"\0") + b"4821"
    file = state / "payclaims"
    file.write_bytes(claims)
    file.chmod(0o600)
    os.chown(file, uid, gid)
    chat.write("/start")
    has("2 payments to check")
    chat.press("Payments to check")
    has("KH-009", "Says paid: ৳2,000, last 4 digits 4821", "সালমা <x>")
    first = chat.data("Received")
    chat.press("Next ›")
    has("KH-026", "less than what is due")
    refused = chat.data("Not found")
    chat.press("Not found")
    has("now sees that the money was not found")
    old = row(9)
    chat.press("Next payment to check")
    has("KH-009")
    chat.press("Received")
    has("Payment saved", "৳2,000")
    assert row(9)["rev"] == old["rev"] + 1 and row(9)["amount"] == 2000
    chat.press("again", data=first)
    has("Payment saved")
    chat.press("older", data=refused)
    has("already settled")
    assert row(9)["rev"] == old["rev"] + 1
    print("PASS bot: payments to check")


def plan():
    chat.write("KH-002")
    old = row(2)
    chat.press("Turn off")
    has("Turn off?")
    assert row(2) == old
    chat.press("Turn off")
    has("Turned off")
    assert row(2)["blocked"] == 1
    chat.press("Open customer")
    has("Status: Turned off")
    chat.press("Turn on")
    chat.press("Turn on")
    assert row(2)["blocked"] == 0
    chat.press("Open customer")
    chat.press("Plan and access")
    has("Tap what you want to change")
    chat.press("Monthly fee")
    chat.write("abc")
    has("Type whole taka")
    chat.write("৬৫০")
    has("→ ৳650", "can no longer be corrected")
    chat.press("‹ Back")
    chat.press("Monthly fee")
    chat.press("৳700")
    chat.press("Confirm")
    assert row(2)["fee"] == 700
    chat.press("Open customer")
    chat.press("Plan and access")
    chat.press("Paid through")
    chat.write("31/2/2027")
    has("Type a date like")
    chat.write("15/3/2027")
    has("→ 15/03/2027")
    chat.press("Confirm")
    assert row(2)["end"] == 20270315
    chat.press("Open customer")
    chat.press("Plan and access")
    chat.press("Grace")
    chat.press("Unlimited")
    has("→ Unlimited")
    chat.press("Confirm")
    assert row(2)["grace"] == -1
    chat.press("Open customer")
    chat.press("Plan and access")
    chat.press("Grace · Unlimited")
    chat.press("✓ Unlimited")
    has("That is what it is now")
    chat.press("Mark as expired")
    chat.press("Confirm")
    assert row(2)["forced"] == 1
    chat.press("Open customer")
    has("Status: Expired")
    chat.press("Plan and access")
    chat.press("Remove the expired mark")
    chat.press("Confirm")
    assert row(2)["forced"] == 0
    # The panel changes the plan while a form is open here.
    chat.press("Open customer")
    chat.press("Plan and access")
    chat.press("Monthly fee")
    chat.press("Free")
    now = row(2)
    r = ask(b"\x01\x12" + ticket + (2).to_bytes(8, "big"))
    version = r[9:25]
    fields = [600, 20270315, 6, 0, 0]
    review = ask(b"\x01\x13" + ticket + (2).to_bytes(8, "big") + version + b"".join(v.to_bytes(8, "big") for v in fields))
    assert review[0] == 0 and ask(b"\x01\x0f" + ticket + review[1:25])[0] == 0
    assert row(2)["fee"] == 600 and row(2)["rev"] == now["rev"] + 1
    chat.press("Confirm")
    has("Nothing was saved", "৳600")
    assert row(2)["fee"] == 600
    print("PASS bot: plan, dates, grace, expired, off and on, a change of the panel in between")


def speeds():
    chat.write("KH-002")
    chat.press("Speed")
    has("Download: Unlimited", "Priority: Normal")
    assert "Save" not in chat.labels()
    chat.press("20")
    chat.press("Change upload")
    chat.write("7")
    chat.press("Change priority")
    has("Download: 20 Mbps", "Upload: 7 Mbps", "Priority: High")
    chat.press("Save")
    chat.press("Open customer")
    has("Speed: 20 / 7 Mbps")
    print("PASS bot: speed and priority")


def people():
    chat.write("KH-002")
    chat.press("Profile")
    chat.press("Name")
    chat.write("ন" * 51)
    has("too long")
    chat.write("রহিম, <b>উদ্দিন</b> & co")
    chat.press("Confirm")
    has("Profile saved", "রহিম, <b>উদ্দিন</b> & co")
    chat.press("Open customer")
    has("রহিম, <b>উদ্দিন</b> & co")
    chat.press("Profile")
    chat.press("Phone")
    chat.write("no number")
    has("digits only")
    chat.write("০১৭০০-০০০০০০")
    chat.press("Confirm")
    chat.press("Open customer")
    has("01700-000000")
    chat.press("Profile")
    chat.press("Phone")
    chat.press("Remove the number")
    has("→ none")
    chat.press("Confirm")
    chat.press("Open customer")
    chat.press("Profile")
    chat.press("Device limit")
    chat.press("2")
    chat.press("Confirm")
    chat.press("Open customer")
    chat.press("Devices")
    has("1 of 2", "02:AB:CD:00:02:01")
    chat.press("Add device")
    has("belong to nobody")
    assert "Galaxy-A15 · …00:01" in chat.labels() and "No name · …00:03" in chat.labels() and not any("Redmi" in one for one in chat.labels()), chat.labels()
    here("phone", 24)
    chat.press("Refresh")
    assert "No name · …00:02" in chat.labels()
    chat.press("Galaxy-A15")
    has("Add device?", MACS["free"])
    chat.press("Confirm")
    has("Device added")
    chat.press("Open customer")
    has("Devices: 2, 1 online")
    chat.press("Devices")
    has("Galaxy-A15", "online", "limit is reached")
    assert "Add device" not in chat.labels()
    chat.press("Replace 1")
    chat.write("02:ab:cd:00:01")
    has("no MAC address")
    chat.write(MACS["taken"])
    chat.press("Confirm")
    has("may belong to another customer")
    chat.press("Replace 1")
    chat.write("02-ab-ee-00-00-09")
    has("Old: 02:AB:CD:00:02:01", "02:AB:EE:00:00:09")
    chat.press("Confirm")
    has("Device replaced")
    chat.press("Open customer")
    chat.press("Devices")
    chat.press("Detach 2")
    has("Detach device?")
    chat.press("Detach")
    has("Device detached")
    chat.press("Open customer")
    has("Devices: 1")
    chat.press("Profile")
    chat.press("Device limit")
    chat.write("1000")
    has("0 to 999")
    chat.write("0")
    chat.press("Confirm")
    chat.press("Open customer")
    chat.press("Devices")
    has("1 of unlimited")
    print("PASS bot: name, phone, limit, devices from the network or typed, replace, detach")


def used():
    chat.write("KH-001")
    has("Devices: 2, 1 online")
    chat.press("Data usage")
    if today.day == 1:  # The readings are of yesterday, so of the month before.
        has("Nothing was counted")
        chat.press("‹ Earlier")
    has("Download: 142.60 GB", "Upload: 18.30 GB", "Total: 160.90 GB")
    chat.press("By device")
    has("160.90 GB")
    chat.press("Year")
    chat.press("‹ Earlier")
    if today.month == 1 and today.day <= 2:  # The first reading is of 23:00 two days ago, see tests/traffic/fill.c.
        chat.press("‹ Earlier")
    has("Nothing was counted")
    chat.press("Later ›")
    chat.press("Day")
    print("PASS bot: data usage")


def codes():
    chat.write("KH-007")
    has("Status: Free")
    assert not any(one.startswith("Pay ৳") for one in chat.labels())
    chat.press("Plan and access")
    chat.press("Guest code")
    has("Code: none")
    chat.write("ab")
    has("4 to 6")
    chat.write("ab-12 c")
    has("none → AB12C")
    chat.press("Confirm")
    has("Guest code AB12C saved")
    chat.press("Open customer")
    chat.press("More")
    chat.press("Guest code")
    has("Code: AB12C")
    chat.press("New code")
    chat.press("‹ Back")
    chat.press("Remove")
    chat.press("Confirm")
    has("Guest code removed")
    chat.write("KH-024")   # also free? 39 has the same kind
    print("PASS bot: guest codes")


def newcomers():
    chat.press("menu", data="h")
    chat.press("Add customer")
    has("1 of 4")
    chat.write("নাসরিন আক্তার")
    has("2 of 4")
    chat.write("01800-000000")
    has("3 of 4")
    chat.press("৳500")
    has("4 of 4")
    chat.press("Galaxy-A15")
    end = (today.replace(day=1) + timedelta(days=62)).replace(day=1)
    has("Check the new customer", "Name: নাসরিন আক্তার", "Phone: 01800-000000", "Monthly fee: ৳500", "Grace: 5 days", "Galaxy-A15")
    chat.press("Change grace")
    chat.press("7 days")
    chat.press("Change date")
    chat.write(day(end))
    has("Paid through: " + day(end), "Grace: 7 days")
    stale = chat.data("Add customer")
    chat.press("Add customer")
    has("Customer added", "KH-041", "Internet until " + day(end))
    lacks("⚠️")
    assert row(41)["fee"] == 500 and row(41)["end"] == int(end.strftime("%Y%m%d")) and row(41)["grace"] == 7
    chat.press("again", data=stale)
    chat.press("menu", data="h")
    has("40 customers")
    chat.write("/add")
    chat.write("Second <one>")
    chat.press("Skip")
    chat.write("0")
    chat.write(MACS["taken"])
    has("Monthly fee: Free")
    lacks("Paid through")
    chat.press("Add customer")
    has("Customer added", "KH-042", "The device was not added")
    chat.press("Open customer")
    has("Status: Free", "Second <one>")
    chat.press("menu", data="h")
    chat.press("Add customer")
    chat.press("Cancel")
    has("41 customers")
    print("PASS bot: add a customer with and without phone, device and fee")


def goodbye():
    chat.write("KH-042")
    chat.press("More")
    chat.press("Delete customer")
    has("Delete customer?", "KH-042", "backup")
    chat.write("yes")
    has("Nothing was deleted")
    chat.press("More")
    chat.press("Delete customer")
    chat.write("kh 42")
    has("Customer deleted")
    assert (state / "backup-1").exists() or list(state.glob("backup-1*"))
    chat.write("KH-042")
    has("Nobody has")
    print("PASS bot: delete only after the number is typed, with a backup")


def failures():
    """Telegram or the router in trouble."""
    global bot, worker
    # The panel works on while the bot does, and the other way round.
    assert ask(b"\x01\x03" + ticket + bytes(8))[0] == 0
    chat.press("menu", data="h")
    # A message that cannot be edited any more is sent again.
    telegram.messages.clear()
    chat.press("menu", data="l:0:0", message=77)
    until(lambda: telegram.messages, "a new menu")
    idle()
    for status, body, shown in ((409, {"ok": False, "description": "Conflict"}, 6), (502, {}, 5), (429, {"ok": False, "parameters": {"retry_after": 1}}, 5)):
        with telegram.lock:
            telegram.fail = [(status, body)]
        telegram.push(unknown={})
        until(lambda: about()["mode"] == shown, "the mode of status %d" % status)
        until(lambda: about()["mode"] == 3, "the bot to come back", 40)
    # A form ends with a restart, and an old Confirm does nothing.
    chat.write("KH-005")
    chat.press("Turn off")
    confirm, old = chat.data("Turn off"), row(5)
    bot.terminate()
    assert bot.wait(timeout=10) == 0
    bot = spawn()
    idle()
    chat.press("old", data=confirm)
    has("nothing was changed")
    assert row(5) == old
    # The worker restarts: the key of the bot opens a new session by itself.
    worker.terminate()
    worker.wait(timeout=10)
    chat.press("menu", data="c:5")
    has("did not answer")
    worker = service()
    chat.press("menu", data="c:5")
    has("KH-005")
    # The session of the bot opens nothing but customers.
    key = (state / "telegram.bot").read_bytes()[8 + 80:8 + 80 + 56]
    opened = ask(b"\x01\x5c" + key)
    assert opened[0] == 0 and len(opened) == 65
    for op, body in ((2, b""), (22, bytes(10)), (25, b"\1"), (36, b"\1\1"), (48, b"\1"), (54, bytes(109)), (74, b"\1"), (76, b"\1"), (83, bytes(5)), (88, b"\1"), (89, TOKEN.encode().ljust(80, b"\0")), (91, b"\1")):
        # Just as with a ticket that nobody has.
        reply = ask(bytes([1, op]) + opened[1:] + body)
        assert reply[0] and reply == ask(bytes([1, op]) + bytes(64) + body), op
    assert ask(bytes([1, 3]) + opened[1:] + bytes(8))[0] == 0
    changed = bytes([key[0]]) + bytes([key[1] ^ 1]) + key[2:]
    assert ask(b"\x01\x5c" + changed) == b"\2" and ask(b"\x01\x5d" + changed + bytes(79)) == b"\2"
    print("PASS bot: errors of Telegram, a restart in a form, a restart of the worker, a session for customers only")


def ends():
    global ticket, password, worker
    # Another bot begins anew: the old account is out.
    ticket = login()
    assert ask(b"\x01\x59" + ticket + OTHER.encode().ljust(80, b"\0")) == b"\0\1"
    until(lambda: about()["bot"] == "second_bot" and about()["mode"] == 3, "the other bot")
    before = telegram.count
    chat.press("x", data="c:1", account=STRANGER)
    idle()
    assert telegram.count == before and not about()["account"]
    telegram.messages.clear()
    assert "Linked" in chat.write(about()["code"])
    # A new password of the panel ends the key.
    worker.terminate()
    worker.wait(timeout=10)
    password = secrets.token_hex(16)
    run(build / "admin", "recover", state, input=password.encode())
    worker = service()
    ticket = login()
    chat.press("menu", data="h")
    has("signed out", "connect it again")
    assert about()["mode"] == 7
    assert ask(b"\x01\x5b" + ticket + b"\1") == b"\0\1" and not (state / "telegram.bot").exists()
    until(lambda: about()["mode"] == 1, "a bot without a token")
    text = log.read_text()
    assert not re.search("AAAAA|BBBBB", text) and not text.strip(), text
    print("PASS bot: another bot, a new password, disconnect, nothing in the log")


def service():
    process = subprocess.Popen([build / "billing", "service", state, runtime, "management", "customer", "absent0"], stdin=subprocess.DEVNULL, **user)
    until(lambda: control.exists() and ask(b"\x01\x03" + bytes(72)) == b"\x02", "the worker")
    return process


worker = bot = None
try:
    log.touch()
    os.chown(log, uid, gid)
    setup()
    worker = service()
    bot = spawn()
    ticket = login()
    until(lambda: about()["mode"] == 1, "the bot")
    for part in (linking, lists, grace_customer, next_month, money_in, plan, speeds, people, used, codes, newcomers, goodbye, failures, ends):
        began = time.monotonic()
        part()
        assert not problems, problems
        print("     %s took %.1f s" % (part.__name__, time.monotonic() - began), flush=True)
    bot.terminate()
    assert bot.wait(timeout=10) == 0, log.read_text()
    worker.terminate()
    assert worker.wait(timeout=10) in (0, 1)
finally:
    for process in (bot, worker):
        if process and process.poll() is None:
            process.kill()
