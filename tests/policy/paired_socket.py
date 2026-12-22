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
