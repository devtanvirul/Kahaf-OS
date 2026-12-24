"""Offline identity lifecycle, never use real state or trust stores."""
from pathlib import Path
import os
import ssl
import subprocess
import sys
import tempfile
import time

binary = sys.argv[1]
ip = "10.23.1.1"


def run(action="tls-init", address=ip, good=False):
    result = subprocess.run([binary, action, root, address], capture_output=True, timeout=8)
    assert result.returncode == (0 if good else 1) and not result.stdout and not result.stderr


def pair():
    return key.read_bytes(), cert.read_bytes()


def check(address):
    assert tls.stat().st_mode & 0o777 == 0o700
    for f in (key, cert):
        assert f.stat().st_mode & 0o777 == 0o600 and f.stat().st_uid == os.getuid()
    ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER).load_cert_chain(cert, key)
    subprocess.run(["openssl", "verify", "-purpose", "sslserver", "-verify_ip", address,
                    "-CAfile", cert, cert], check=True, stdout=subprocess.DEVNULL)


with tempfile.TemporaryDirectory() as folder:
    root = Path(folder)
    tls = root / "tls"
    key, cert = tls / "server.key", tls / "server.crt"
    for invalid in ("", "::", "0.0.0.0", "127.0.0.1", "8.8.8.8", "10.0.0.1,DNS:other",
                    "::ffff:10.23.1.1", "fe80::1", "192.168.0.256"):
        run(address=invalid)
    run("tls-rotate")
    assert not tls.exists()
    tls.symlink_to(root)
    run()
    run("tls-rotate")
    tls.unlink()
    root.chmod(0o755)
    run()
    root.chmod(0o700)
    # Only one of two competing first-use requests may publish a pair.
    contenders = [subprocess.Popen([binary, "tls-init", root, ip]) for _ in range(2)]
    assert sorted(p.wait(timeout=8) for p in contenders) == [0, 1]
    check(ip)
    before = pair()
    run()
    run("tls-rotate", "0.0.0.0")
    key.chmod(0o644)
    run("tls-rotate")
    key.chmod(0o600)
    alias = root / "key-copy"
    os.link(key, alias)
    run("tls-rotate")
    alias.unlink()
    extra = tls / "unrelated"
    extra.touch()
    run("tls-rotate")
    extra.unlink()
    assert pair() == before
    run("tls-rotate", "fd42:1::1", True)
    check("fd42:1::1")
    assert all(a != b for a, b in zip(before, pair()))
    assert not list(root.glob(".tls.*"))
    # A power cut at any moment leaves a complete pair, and the next attempt
    # clears up what the cut left behind.
    # The cuts spread over the time this machine needs for a whole rotation.
    cuts, seen, needed = 0, set(), []
    for _ in range(5):
        start = time.monotonic()
        run("tls-rotate", good=True)
        needed.append(time.monotonic() - start)
    whole = sorted(needed)[2]
    for step in range(120):
        job = subprocess.Popen([binary, "tls-rotate", root, ip], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        time.sleep(step % 40 / 30 * whole)
        job.kill()
        cuts += job.wait() != 0
        ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER).load_cert_chain(cert, key)
        assert sorted(one.name for one in tls.iterdir()) == [".kahaf-managed", "server.crt", "server.key"]
        seen.add(cert.read_bytes())
    assert cuts > 10 and len(seen) > 1, (cuts, len(seen))
    foreign = root / ".tls.foreign"
    foreign.symlink_to(root)
    kept = root / ".tls.kept12"
    kept.mkdir()
    (kept / "unrelated").touch()
    run("tls-rotate", good=True)
    check(ip)
    foreign.unlink()
    assert (kept / "unrelated").exists()
    (kept / "unrelated").unlink()
    kept.rmdir()
    assert not list(root.glob(".tls.*"))
    (tls / ".kahaf-managed").unlink()
    run("tls-rotate")
print("PASS private TLS identity, IP SAN, no overwrite, rotation and unmanaged-file protection, power cuts")
