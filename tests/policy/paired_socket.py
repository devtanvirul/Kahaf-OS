"""Authenticated report-only comparison in a private disposable directory."""
import sqlite3
import struct


def verify(state, client, login, ticket, big, yesterday):
    folder = state / "paired-copy"
    daily = folder / "usage.db"
    missing = state / "moved-pair"

    def review(code=0, auth=ticket):
        rc, frame = client.exchange(bytes([1,30])+auth+b"\x01",196)
        assert rc == code, (rc, code)
        if code:
            assert not frame
            return
        dates = struct.unpack(">5I",frame[16:36])
        totals = struct.unpack(">20Q",frame[36:])
        assert dates[1:] == (int(yesterday.strftime("%Y%m%d")),)*4
        assert totals[:4] == (big+21,70,big+21,70)
        assert totals[4:10] == (0,)*6 and totals[-2:] == (1,1)
        return frame[:16]

    def finish(handle, code, op=31, auth=ticket):
        assert client.exchange(bytes([1,op])+auth+handle,1) == (code,b"" if code else b"\x01")

    for pos in (0,32):
        bad = bytearray(ticket)
        bad[pos] ^= 1
        review(2,bytes(bad))
    for data in (b"",b"\x00",b"\x01extra"):
        assert client.exchange(bytes([1,30])+ticket+data,196) == (4,b"")
    def preview(data=b"\x02",code=0,auth=ticket):
        rc, reply=client.exchange(bytes([1,33])+auth+data,92)
        assert rc==code, (rc,code)
        if code:
            assert not reply
            return
        return reply[:16],struct.unpack(">8Q",reply[28:])

    selected=b"\x01"+struct.pack(">4Q",2,1,big,1)
    for invalid in (b"", b"\x01", b"\x03", b"\x02"+selected[1:],
                    selected[:-1],selected+selected[1:],b"\x01"+struct.pack(">QQ",2,big),
                    b"\x01"+struct.pack(">QQ",2**63,1),b"\x01"+selected[1:17]*8):
        preview(invalid,4)
    for pos in (0,32):
        bad=bytearray(ticket)
        bad[pos]^=1
        preview(selected,2,bytes(bad))
    token,totals=preview(selected)
    assert totals==(2,1,0,1,big+2,20,19,50)
    finish(token,2,34,bytes(bad))
    finish(token,4,31)
    finish(token,0,34)
    finish(token,4,34)
    token,totals=preview()
    assert totals==(7,1,1,0,big+21,70,0,0)
    finish(token,0,35)
    finish(token,4,34)
    token,_=preview()
    latest,_=preview(selected)
    finish(token,4,34)
    live=state/"usage.db"
    mode=live.stat().st_mode & 0o777
    live.chmod(mode | 0o044)
    live.chmod(mode)
    finish(latest,4,34)
    token,_=preview()
    finish(review(),0)
    finish(token,4,34)
    print("PASS authenticated traffic review, exact impact, CSRF, changed permissions, cancel and replay")
    folder.rename(missing)
    review(4)
    folder.symlink_to(missing, target_is_directory=True)
    review(4)
    folder.unlink()
    missing.rename(folder)
    for path in (folder,daily,folder/"ledger.db"):
        token = review()
        mode = path.stat().st_mode & 0o777
        path.chmod(mode | 0o044)
        finish(token,4)
        review(4)
        path.chmod(mode)
        finish(token,4)
    token = review()
    sidecar = folder/"usage.db-wal"
    sidecar.touch(mode=0o600)
    finish(token,4)
    sidecar.unlink()
    token = review()
    conn = sqlite3.connect(daily)
    try:
        with conn:
            conn.execute("UPDATE usage_daily SET up=up+1 WHERE device IN (0,1)")
        finish(token,4)
        with conn:
            conn.execute("UPDATE usage_daily SET up=up-1 WHERE device IN (0,1)")
    finally:
        conn.close()
    old = review()
    latest = review()
    finish(old,4)
    finish(latest,2,auth=bytes(bad))
    finish(latest,0,32)
    finish(latest,4)
    token = review()
    finish(token,0)
    finish(token,4)
    token = review()
    assert client.exchange(bytes([1,2])+ticket,0)==(0,b"")
    finish(token,2)
    fresh=login()
    finish(token,4,auth=fresh)
    print("PASS paired report exact totals, private copies, session, CSRF, stale handles, cancel and logout")
    return fresh,review(auth=fresh)
