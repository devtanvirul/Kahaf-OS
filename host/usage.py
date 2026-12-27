"""Private report adapter for the isolated host service. No public routes."""
import struct
from worker import cursor, exchange

BUCKET = struct.Struct(">IIHHBQQQ")


def bucket(data, at):
    first, last, elapsed, recorded, flags, up, down, total = BUCKET.unpack_from(data, at)
    if (first > last or not first or recorded > elapsed or elapsed > 366
            or flags & ~31 or total != up + down):
        raise ValueError("Invalid report")
    return dict(first=first, last=last, elapsed=elapsed, recorded=recorded, flags=flags,
                up=str(up), down=str(down), total=str(total))


def read_usage(sock, body, ticket):
    """Caller supplies the trusted socket and ticket separately from the body."""
    if not isinstance(body, dict) or set(body) != {"kind", "owner", "device", "period", "offset", "next"}:
        raise ValueError
    kind, mode, offset, token = (body[k] for k in ("kind", "period", "offset", "next"))
    owner, device = cursor(body["owner"]), cursor(body["device"])
    if (kind not in ("devices", "chart") or not owner or (kind == "devices" and device)
            or type(mode) is not int or not 0 <= mode <= 3
            or type(offset) is not int or not -30000 <= offset <= 0
            or not isinstance(token, str) or len(token) not in (0, 32)
            or any(c not in "0123456789abcdef" for c in token)
            or not isinstance(ticket, bytes) or len(ticket) != 64):
        raise ValueError
    op = 5 if kind == "devices" else 6
    packet = bytes((1, op)) + ticket + struct.pack(">QQBH", owner, device, mode, -offset)
    rc, data = exchange(sock, packet + bytes.fromhex(token), 190)
    if rc:
        return {1: 404, 2: 403, 4: 400}.get(rc, 503), {}
    count, more = data[:2]
    if (count > 3 or more > 1 or (more and count != 3)
            or (not more and any(data[2:18])) or any(data[55+count*45:])):
        return 503, {}
    rows = []
    try:
        summary = bucket(data, 18)
        for i in range(count):
            at = 55 + i*45
            ident = int.from_bytes(data[at:at+8], "big")
            if not 0 < ident < 2**63:
                return 503, {}
            rows.append(dict(id=str(ident), usage=bucket(data, at+8)))
    except ValueError:
        return 503, {}
    return 200, dict(summary=summary, rows=rows, next=data[2:18].hex() if more else "")


def read_billing(sock, body, ticket):
    if set(body) != {"owner", "before"}:
        raise ValueError
    owner, before = cursor(body["owner"]), cursor(body["before"])
    if not owner:
        raise ValueError
    rc, payload = exchange(sock, b"\x01\x07" + ticket + struct.pack(">QQ", owner, before), 80)
    if rc:
        return {1: 404, 2: 403, 4: 400}.get(rc, 503), {}
    return decode_entry(payload, owner, before)


def decode_entry(payload, owner, before):
    fields = struct.unpack(">10Q", payload)
    ident, rev, op, day, amount, months, fee, credit, end, base = fields
    if (max(fields) >= 2**63 or ident != owner or (before and rev != before-1)
            or op > 4 or months > 120 or not 10000101 <= end <= 99991231
            or (rev and (not op or base >= rev or not 10000101 <= day <= 99991231))
            or (not rev and (op or base or day))):
        return 503, {}
    return 200, dict(zip(("owner", "revision", "op", "day", "amount", "months",
                          "fee", "credit", "end", "base"), map(str, fields)))


def read_quote(sock, body, ticket):
    if set(body) != {"owner", "value", "unit", "basis"}:
        raise ValueError
    owner, value = cursor(body["owner"]), cursor(body["value"])
    unit = ("amount", "months").index(body["unit"])
    basis = ("auto", "paid", "daily").index(body["basis"])
    if not owner or not value:
        raise ValueError
    packet = b"\x01\x08" + ticket + struct.pack(">QQBB", owner, value, unit, basis)
    rc, payload = exchange(sock, packet, 64)
    if rc:
        return {1: 404, 2: 403, 4: 400}.get(rc, 503), {}
    fields = struct.unpack(">8Q", payload)
    ident, rev, day, amount, months, fee, credit, end = fields
    if (max(fields) >= 2**63 or ident != owner or not 10000101 <= day <= 99991231
            or months > 120 or (months and credit >= fee) or not 10000101 <= end <= 99991231
            or (months if unit else amount) != value):
        return 503, {}
    return 200, dict(zip(("owner", "revision", "day", "amount", "months",
                          "fee", "credit", "end"), map(str, fields)))


METHODS = ("", "Cash", "bKash", "Nagad", "Bank", "Other")


def payment_note(sock, body, ticket):
    if set(body) != {"owner","revision"}:
        raise ValueError
    owner, revision = cursor(body["owner"]), cursor(body["revision"])
    if not owner or not revision:
        raise ValueError
    ids = struct.pack(">QQ", owner, revision)
    rc, data = exchange(sock, b"\x01\x0c" + ticket + ids, 210)
    if rc:
        return {1:404, 2:403, 4:400}.get(rc, 503), {}
    method, length = data[16:18]
    if (data[:16] != ids or method > 5 or length > 192 or (not method and length)
            or any(data[18+length:]) or 0 in data[18:18+length]):
        return 503, {}
    return 200, dict(method=METHODS[method], reference=data[18:18+length].decode())


def payment(sock, body, ticket, review):
    owner = cursor(body["owner"])
    if not owner:
        raise ValueError
    if review:
        required = {"owner", "revision", "amount", "op", "basis"}
        if set(body) not in (required, required | {"method", "reference"}):
            raise ValueError
        rev, amount = cursor(body["revision"]), cursor(body["amount"])
        op = ("pay", "correct", "undo").index(body["op"]) + 1
        basis = ("auto", "paid", "daily").index(body["basis"])
        packet = b"\x01\x09" + ticket + struct.pack(">QQQBB", owner, rev, amount, op, basis)
        if "method" in body:
            method = METHODS.index(body["method"])
            if not method or op == 3 or not isinstance(body["reference"], str):
                raise ValueError
            reference = body["reference"].encode()
            if len(reference) > 192 or b"\0" in reference:
                raise ValueError
            packet += bytes([method]) + reference
    else:
        if set(body) != {"owner", "approval"}:
            raise ValueError
        approval = body["approval"]
        if (not isinstance(approval, str) or len(approval) != 32
                or any(c not in "0123456789abcdef" for c in approval)):
            raise ValueError
        packet = b"\x01\x0a" + ticket + struct.pack(">Q", owner) + bytes.fromhex(approval)
    rc, payload = exchange(sock, packet, 96 if review else 81)
    if rc:
        return {1: 404, 2: 403, 4: 400}.get(rc, 503), {}
    code, entry = decode_entry(payload[:80], owner, 0)
    if code != 200:
        return code, {}
    if review:
        if (entry["revision"] != str(rev+1) or entry["op"] != str(op)
                or entry["amount"] != str(amount)):
            return 503, {}
        entry["approval"] = payload[80:].hex()
    else:
        if payload[80] > 1 or entry["op"] not in ("1", "2", "3"):
            return 503, {}
        entry["duplicate"] = bool(payload[80])
    return 200, entry


def collection(sock, body, ticket):
    if set(body) not in ({"owner", "filter", "next"}, {"owner", "filter", "next", "query"}):
        raise ValueError
    owner, state, token = cursor(body["owner"]), cursor(body["filter"]), body["next"]
    if (state > 2 or not isinstance(token, str) or len(token) not in (0, 32)
            or any(c not in "0123456789abcdef" for c in token)):
        raise ValueError
    packet = b"\x01\x0b" + ticket + struct.pack(">QB", owner, state) + bytes.fromhex(token)
    query = body.get("query", "")
    if not isinstance(query, str) or len(query.encode()) > 192 or "\0" in query:
        raise ValueError
    if query:
        packet = (b"\x01\x0d" + ticket + struct.pack(">QBB", owner, state, bool(token))
                  + bytes.fromhex(token) + query.encode())
    rc, data = exchange(sock, packet, 183)
    if rc:
        return {2:403, 4:400}.get(rc, 503), {}
    count, more, handle, collected, due, free, credit, today = struct.unpack_from(">BB16s4QI", data)
    if (count > 3 or more > 1 or (more and count != 3) or (not more and any(handle))
            or not 20000101 <= today <= 99991231 or any(data[54+count*43:])):
        return 503, {}
    rows = []
    for i in range(count):
        ident, revision, amount, balance, day, end, months, op, void = struct.unpack_from(
            ">4Q2I3B", data, 54+i*43)
        if (not ident or not revision or max(ident, revision, amount, balance) >= 2**63
                or (owner and owner != ident) or not 10000101 <= day <= today
                or not 10000101 <= end <= 99991231 or months > 120 or op not in (1, 2)
                or void > 1 or (state and state != void+1)):
            return 503, {}
        rows.append(dict(owner=str(ident), revision=str(revision), amount=str(amount),
                         credit=str(balance), day=day, end=end, months=months, op=op, reversed=bool(void)))
    return 200, dict(today=today, collected=str(collected), due=str(due), free=str(free),
                     credit=str(credit), next=handle.hex() if more else "", rows=rows)


def customer_action(sock, action, body, ticket):
    owner = cursor(body["owner"])
    packet = bytes((1, action)) + ticket + struct.pack(">Q", owner)
    if action in (16,18,20):
        if set(body) != {"owner"}:
            raise ValueError
    elif action == 21:
        keys = ("version","revision","down","up","priority")
        if set(body) != {"owner",*keys} or not owner:
            raise ValueError
        packet += struct.pack(">5Q", *(cursor(body[k]) for k in keys))
    elif action == 19:
        keys = ("version","revision","fee","end","graceCode","blocked","forced")
        if set(body) != {"owner",*keys} or not owner:
            raise ValueError
        packet += struct.pack(">7Q", *(cursor(body[k]) for k in keys))
    elif action == 17:
        if set(body) != {"owner","version","device","previous","next"} or not owner:
            raise ValueError
        old, new = body["previous"], body["next"]
        if not all(isinstance(x,str) and len(x) in (0,12) and
                   all(c in "0123456789ABCDEF" for c in x) for x in (old,new)):
            raise ValueError
        packet += struct.pack(">QQB",cursor(body["version"]),cursor(body["device"]),len(old))
        packet += (old+new).encode("ascii")
    elif action == 15:
        if set(body) != {"owner", "approval"} or not owner:
            raise ValueError
        approval = body["approval"]
        if (not isinstance(approval, str) or len(approval) != 32
                or any(c not in "0123456789abcdef" for c in approval)):
            raise ValueError
        packet += bytes.fromhex(approval)
    else:
        if set(body) != {"owner","version","cap","fee","end","grace","phone","name"}:
            raise ValueError
        if not all(isinstance(body[k],str) for k in ("phone","name")):
            raise ValueError
        name, phone = body["name"].encode(), body["phone"].encode()
        cap, fee, end = (cursor(body[k]) for k in ("cap","fee","end"))
        grace = -1 if body["grace"] == "-1" else cursor(body["grace"])
        if (not 1 <= len(name) <= 128 or len(phone)>24 or cap>999 or fee>999999
                or end>21991231 or grace>9999 or b"\0" in name+phone):
            raise ValueError
        packet += struct.pack(">Q4IB",cursor(body["version"]),cap,fee,end,grace+1,len(name))+name+phone
    rc, data = exchange(sock, packet, {14:24,15:8,16:186,17:24,18:72,19:24,20:48,21:24}[action])
    if rc:
        return {1:404, 2:403, 4:400}.get(rc, 503), {}
    ident = int.from_bytes(data[:8], "big")
    if ident >= 2**63 or (ident != owner and (action != 14 or owner)) or (not ident and action != 16):
        return 503, {}
    result = dict(owner=str(ident))
    if action == 16:
        version, cap, today, name, phone = struct.unpack(">QII129s33s", data[8:])
        result.update(version=str(version), cap=str(cap), today=str(today),
                      name=name.rstrip(b"\0").decode(), phone=phone.rstrip(b"\0").decode())
    if action == 18:
        values = struct.unpack(">8Q",data[8:])
        if max(values)>=2**63 or max(values[-2:])>1 or values[5]>2**31:
            return 503, {}
        keys = ("version","revision","fee","credit","end","graceCode","blocked","forced")
        result.update(zip(keys,map(str,values)))
    if action == 20:
        values = struct.unpack(">5Q",data[8:])
        if max(values)>=2**63 or max(values[2:4])>9999 or values[4]>2:
            return 503, {}
        result.update(zip(("version","revision","down","up","priority"),map(str,values)))
    if action in (14,17,19,21):
        result["approval"] = data[8:].hex()
    return 200, result


def portal_action(sock, op, body, ticket):
    """Only the authenticated lab dispatcher selects the operation and ticket."""
    if set(body) != {"frame"} or not isinstance(body["frame"], str):
        raise ValueError
    data = bytes.fromhex(body["frame"])
    low, high, expected = {22:(10, 10, 210), 23:(28, 127, 16), 24:(16, 16, 8),
                           25:(1, 1, 1), 26:(1, 1, 200), 27:(16, 16, 1),
                           28:(16, 16, 48), 29:(16, 16, 1), 30:(1, 1, 196),
                           31:(16, 16, 1), 32:(16, 16, 1), 33:(1, 113, 92),
                           34:(16, 16, 1), 35:(16, 16, 1)}[op]
    if not low <= len(data) <= high or data.hex() != body["frame"]:
        raise ValueError
    rc, result = exchange(sock, bytes((1, op)) + ticket + data, expected)
    if rc:
        return {2:403, 3:429, 4:400}.get(rc, 503), {}
    return 200, {"frame":result.hex()}
