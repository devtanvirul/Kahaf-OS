"""Exercise the trusted settings-only bridge without giving customer code admin state."""
import concurrent.futures
import pathlib
import shutil
import sqlite3
import struct
import subprocess
import tempfile

root = pathlib.Path.cwd()
with tempfile.TemporaryDirectory(dir=root) as folder:
    admin = pathlib.Path(folder) / "admin"
    customer = pathlib.Path(folder) / "customer"
    admin.mkdir(mode=0o700)
    customer.mkdir(mode=0o700)
    shutil.copyfile("portal-lab.db", admin / "payments-lab.db")
    shutil.copyfile("portal-lab.db", customer / "portal-lab.db")
    shutil.copyfile("portal.leases", customer / "portal.leases")
    assert not (customer / "payments-lab.db").exists()

    def export():
        return subprocess.check_output([root / "portal_publish", "export"], cwd=admin, timeout=10)

    def publish(frame, expected=0):
        result = subprocess.run([root / "portal_publish", "import"], cwd=customer,
                                input=frame, capture_output=True, timeout=10)
        assert result.returncode == expected and not result.stdout

    def display():
        wire = bytes([0,192,0,2,2,2,171,0,0,0,1])
        result = subprocess.check_output([root / "portal_worker"], cwd=customer, input=wire, timeout=10)
        length, output = result.split(b"\n",1)
        return output[:int(length)], output[int(length):]

    old = export()
    old_proof, _ = display()
    revision, size = struct.unpack(">QH", old[:10])
    assert len(old) == 10 + size
    fields = old[10:].decode().split("\x1f")
    fields[0] = "নতুন নেট"
    fields[4] = "নতুন বার্তা {name}"
    data = "\x1f".join(fields).encode()
    with sqlite3.connect(admin / "payments-lab.db") as source:
        source.execute("UPDATE portal_settings SET revision=revision+1,payload=?", (data.decode(),))
        # Readers may only export committed revisions.
        with concurrent.futures.ThreadPoolExecutor() as pool:
            pending = pool.submit(export)
            source.commit()
            assert pending.result(timeout=10) in (old, struct.pack(">QH",revision+1,len(data))+data)
    source.close()
    fresh = export()
    assert fresh == struct.pack(">QH",revision+1,len(data))+data
    assert b"0123456789" not in fresh
    publish(fresh[:-1],1)
    publish(fresh+b"x",1)
    # A renderer racing publication must see either whole revision.
    with concurrent.futures.ThreadPoolExecutor() as pool:
        before = pool.submit(display)
        publish(fresh)
        _, page = before.result(timeout=10)
        assert ("নতুন নেট".encode() in page) == ("নতুন বার্তা".encode() in page)
    publish(fresh)
    publish(old,1)
    conflicting = fresh.replace("নতুন নেট".encode(), "অন্য নেট".encode())
    publish(conflicting,1)
    _, page = display()
    assert "নতুন নেট".encode() in page and "নতুন বার্তা".encode() in page
    ack = bytes([1,192,0,2,2,2,171,0,0,0,1])+old_proof
    assert subprocess.run([root / "portal_worker"], cwd=customer, input=ack,
                          capture_output=True, timeout=10).returncode == 2
    assert display()[0]
    assert not (customer / "payments-lab.db").exists()
print("PASS settings-only publication, atomic rendering, retry and stale proof")
