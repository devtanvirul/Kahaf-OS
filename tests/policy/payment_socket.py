"""Separate writable copy. The ordinary report database must stay unchanged."""
import shutil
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
    finally:
        process.kill()
        process.wait()
    process = start()
    try:
        assert client.exchange(lost, 81) == (2, b"")
        ticket = login()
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
