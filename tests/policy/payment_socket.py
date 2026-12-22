"""Separate writable copy. The ordinary report database must stay unchanged."""
import shutil
import sqlite3
import struct
import subprocess
import time


def verify(folder, client, secret):
    state = folder / "state"
    command = [folder.parent / "writer", "--isolated-writer", state, folder / "run"]
    db = state / "payments-lab.db"
    original = state / "billing.db"

    def refused():
        assert subprocess.run(command, timeout=10).returncode == 1

    def start():
        process = subprocess.Popen(command, stdin=subprocess.DEVNULL)
        try:
            for _ in range(200):
                assert process.poll() is None
                if client.exchange(b"\x01\x09", 96) == (4, b""):
                    return process
                time.sleep(.04)
            raise AssertionError("writer not ready")
        except BaseException:
            process.kill()
            process.wait()
            raise

    def login():
        rc, ticket = client.exchange(b"\x01\x01" + secret, 64)
        assert not rc and len(ticket) == 64
        return ticket

    def settings(ticket):
        output = bytearray()
        version = total = 0
        while not total or len(output) < total:
            packet = b"\x01\x16" + ticket + struct.pack(">QH", version, len(output))
            rc, data = client.exchange(packet, 210)
            assert not rc
            rev, size = struct.unpack(">QH", data[:10])
            assert rev and 0 < size <= 5150 and (not version or (version, total) == (rev, size))
            version, total = rev, size
            output.extend(data[10:10+min(200, total-len(output))])
        return version, bytes(output)

    def review(ticket, version, body):
        handle = bytes(16)
        for offset in range(0, len(body), 192):
            chunk = body[offset:offset+192]
            final = offset + len(chunk) == len(body)
            packet = b"\x01\x17" + ticket + struct.pack(">QHB", version, offset, final) + handle + chunk
            rc, handle = client.exchange(packet, 16)
            assert not rc and len(handle) == 16
            if not final:
                assert client.exchange(b"\x01\x18" + ticket + handle, 8) == (4, b"")
                if offset:
                    assert client.exchange(packet, 16) == (4, b"")
        return handle

    refused()
    db.symlink_to(original)
    refused()
    db.unlink()
    shutil.copyfile(original, db)
    db.chmod(0o644)
    refused()
    db.chmod(0o600)
    process = start()
    try:
        refused()
        ticket = login()
        initial = settings(ticket)
        assert initial[0] == 1 and initial[1].endswith(b"\x1f0")
        payload = "\x1f".join(("বাংলা", "+৮৮০ ১৭০০ ০০০০০০", "বিল {bill}", "গ্রেস",
                              "ক"*648 + "\nখ", "শেষ", "নাম {name}", "0")).encode()
        handle = review(ticket, 1, payload)
        assert settings(ticket) == initial
        bad = ticket[:-1] + bytes([ticket[-1] ^ 1])
        assert client.exchange(b"\x01\x18" + bad + handle, 8) == (2, b"")
        commit = b"\x01\x18" + ticket + handle
        assert client.exchange(commit, 8) == (0, struct.pack(">Q", 2))
        assert client.exchange(commit, 8) == (4, b"")
        assert settings(ticket) == (2, payload)
        stale = review(ticket, 2, initial[1])
        ticket = login()
        assert client.exchange(b"\x01\x18" + ticket + stale, 8) == (4, b"")
        race = review(ticket, 2, initial[1])
        with sqlite3.connect(db) as other:
            other.execute("UPDATE portal_settings SET revision=revision+1")
        other.close()
        assert client.exchange(b"\x01\x18" + ticket + race, 8) == (4, b"")
        assert client.exchange(b"\x01\x16" + ticket + struct.pack(">QH", 2, 200), 210) == (4, b"")
        assert settings(ticket) == (3, payload)
        invalid = b"A\x1fjavascript:bad\x1f\x1fg\x1fm\x1fe\x1fx\x1f0"
        packet = b"\x01\x17" + ticket + struct.pack(">QHB", 3, 0, 1) + bytes(16) + invalid
        assert client.exchange(packet, 16) == (4, b"")
        pending_settings = review(ticket, 3, initial[1])
        def action(op, data=b"\x01", size=1):
            return client.exchange(bytes((1,op))+ticket+data, size)
        assert action(25)==(0,b"\x01")
        rc, first = action(26,size=200)
        assert not rc and action(28,first[:16],48)==(0,bytes(48))
        assert action(29,bytes(16))==(4,b"")
        assert action(29,first[:16])==(0,b"\x01")
        assert action(27,first[:16])==(4,b"")
        assert action(28,first[:16],48)==(4,b"")
        assert not (state/"ledger-candidate").exists()

        def prepare(rev, op, amount):
            return b"\x01\x09" + ticket + struct.pack(">QQQBB", 1, rev, amount, op, 0)

        def confirm(token):
            return b"\x01\x0a" + ticket + struct.pack(">Q", 1) + token

        rc, preview = client.exchange(prepare(4, 1, 375), 96)
        assert not rc and len(preview) == 96
        args = struct.unpack(">10Q", preview[:80])
        assert args[:3] == (1, 5, 1) and args[4:8] == (375, 1, 500, 0)
        packet = confirm(preview[80:])
        assert client.exchange(packet[:-1], 81) == (4, b"")
        invalid = bytearray(packet)
        invalid[34] ^= 1
        assert client.exchange(bytes(invalid), 81) == (2, b"")
        assert client.exchange(packet, 81) == (0, preview[:80] + b"\0")
        assert client.exchange(packet, 81) == (2, b"")
        assert client.exchange(prepare(4, 1, 375), 96) == (4, b"")
        rc, pending = client.exchange(prepare(5, 2, 500), 96)
        assert not rc
        lost = confirm(pending[80:])
        owner = 9007199254740993
        device = struct.pack(">QQQB", owner, 1, 0, 0) + b"02FC00000001"
        assert client.exchange(b"\x01\x11" + ticket + device[:-1], 24) == (4, b"")
        rc, binding = client.exchange(b"\x01\x11" + ticket + device, 24)
        assert not rc and binding[:8] == struct.pack(">Q", owner)
        rc, active_handle = action(26,size=200)
        assert not rc
    finally:
        process.kill()
        process.wait()
    process = start()
    try:
        assert client.exchange(lost, 81) == (2, b"")
        ticket = login()
        assert settings(ticket) == (3, payload)
        assert action(27,active_handle[:16])==(4,b"")
        assert action(25)==(4,b"")
        rc, renewed = action(26,size=200)
        assert not rc and action(27,renewed[:16])==(0,b"\x01")
        assert action(27,renewed[:16])==(4,b"")
        print("PASS recovery cancellation, replay rejection, restart and fresh staging")
        assert client.exchange(b"\x01\x18" + ticket + pending_settings, 8) == (4, b"")
        print("PASS portal settings authenticated chunks, CSRF, exact Bengali, replay and restart")
        assert client.exchange(confirm(pending[80:]), 81) == (2, b"")
        assert client.exchange(b"\x01\x0f" + ticket + binding, 8) == (2, b"")
        assert client.exchange(b"\x01\x04" + ticket + struct.pack(">QQ", owner, 0), 20) == (1, b"")
        print("PASS pending device approval refused after writer restart")
        latest = b"\x01\x07" + ticket + struct.pack(">QQ", 1, 0)
        assert client.exchange(latest, 80) == (0, preview[:80])
        for rev, op, amount in ((5, 2, 500), (6, 3, 0)):
            rc, review = client.exchange(prepare(rev, op, amount), 96)
            assert not rc
            assert client.exchange(confirm(review[80:]), 81) == (0, review[:80] + b"\0")
        final = struct.unpack(">10Q", client.exchange(latest, 80)[1])
        assert final[1:3] == (7, 3) and final[7:10] == (125, 20270131, 4)
        db.chmod(0o644)
        assert client.exchange(latest, 80) == (5, b"")
        db.chmod(0o600)
        assert client.exchange(latest, 80) == (5, b"")
    finally:
        process.terminate()
        assert process.wait(timeout=8) == 0
    print("PASS isolated payment socket, crash, durable history, correction and reversal")
