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


def make(*args, good=True):
    result = subprocess.run([binary, *args], capture_output=True, timeout=8)
    assert result.returncode == (0 if good else 1) and not result.stdout and not result.stderr, args


def verified(leaf, address, root_cert):
    """As a device that trusts the authority and nothing else."""
    return subprocess.run(["openssl", "verify", "-x509_strict", "-purpose", "sslserver", "-verify_ip", address,
                           "-no-CApath", "-no-CAstore", "-CAfile", root_cert, leaf], capture_output=True).returncode == 0


def text(path, *what):
    return subprocess.check_output(["openssl", "x509", "-in", path, "-noout", *what], text=True)


# The owner's own authority: two addresses, nothing else in the world.
with tempfile.TemporaryDirectory() as folder:
    root, FAR = Path(folder), "10.99.0.1"
    far, ca = root / "remote", root / "ca"
    far.mkdir(mode=0o700)
    trust = ca / "server.crt"
    for wrong in (("8.8.8.8",), ("fd42::1",), ("10.23.1.1", "8.8.8.8"), ("10.23.1.1,permitted;DNS:com",), ("",)):
        make("ca-init", root, *wrong, good=False)
    make("ca-rotate", root, ip, good=False)
    make("ca-end", root, good=False)
    assert not ca.exists()
    # Without one the certificate signs itself, whatever stands in its place.
    make("tls-init", root, ip, ca)
    own = root / "tls/server.crt"
    assert verified(own, ip, own)
    make("ca-init", root, ip, FAR)
    make("ca-init", root, ip, good=False)
    assert ca.stat().st_mode & 0o777 == 0o700 and {one.name: one.stat().st_mode & 0o777 for one in ca.iterdir()} == {
        "server.key": 0o600, "server.crt": 0o600, ".kahaf-managed": 0o600}
    about = text(trust, "-ext", "nameConstraints,basicConstraints,keyUsage")
    assert "CA:TRUE, pathlen:0" in about and "Certificate Sign" in about and "IP:10.23.1.1/255.255.255.255" in about and "DNS:kahaf.invalid" in about, about
    assert subprocess.run(["openssl", "x509", "-in", trust, "-noout", "-checkend", str(7299 * 86400)], capture_output=True).returncode == 0
    make("tls-rotate", root, ip, ca)
    make("tls-init", far, FAR, ca)
    other = far / "tls/server.crt"
    assert verified(own, ip, trust) and verified(other, FAR, trust)
    assert "Kahaf router 10.23.1.1" in text(own, "-issuer") and "Kahaf private administration" in text(own, "-subject")
    # A new certificate later: the devices that know the authority notice nothing.
    first = own.read_bytes()
    make("tls-rotate", root, ip, ca)
    assert own.read_bytes() != first and verified(own, ip, trust)
    # Whoever has the key cannot use it for another place.
    key = root / "evil.key"
    subprocess.run(["openssl", "genpkey", "-algorithm", "EC", "-pkeyopt", "ec_paramgen_curve:prime256v1", "-out", key], check=True, capture_output=True)
    for name, value, fine in (("IP", "10.23.1.1", True), ("IP", "10.23.1.9", False), ("DNS", "bank.example", False), ("IP", "fd42::1", False)):
        (root / "ext").write_text(f"subjectAltName={name}:{value}\nextendedKeyUsage=serverAuth\nbasicConstraints=critical,CA:FALSE\n"
                                  "authorityKeyIdentifier=keyid\nsubjectKeyIdentifier=hash\nkeyUsage=critical,digitalSignature\n")
        subprocess.run(f"openssl req -new -key {key} -subj /CN=x | openssl x509 -req -CA {trust} -CAkey {ca}/server.key -days 9 "
                       f"-set_serial 7 -extfile {root}/ext -out {root}/evil.crt", shell=True, check=True, capture_output=True)
        result = subprocess.run(["openssl", "verify", "-no-CApath", "-no-CAstore", "-CAfile", trust, root / "evil.crt"], capture_output=True, text=True)
        assert (result.returncode == 0) == fine and (fine or "permitted subtree violation" in result.stderr), (value, result)
    for one in ("evil.key", "evil.crt", "ext"):
        (root / one).unlink()
    # For an address outside of it, a warning is better than an error that nobody can pass.
    make("tls-rotate", root, "10.23.1.7", ca)
    assert verified(own, "10.23.1.7", own) and not verified(own, "10.23.1.7", trust)
    # A damaged, open or foreign authority does not take the panel away.
    kept = (ca / "server.key").read_bytes()
    for damage in (lambda: (ca / "server.key").write_bytes(b"x"), lambda: (ca / "server.key").chmod(0o644), lambda: (ca / "server.crt").write_bytes(first)):
        damage()
        make("tls-rotate", root, ip, ca)
        assert verified(own, ip, own)
        (ca / "server.key").write_bytes(kept)
        (ca / "server.key").chmod(0o600)
    make("ca-rotate", root, ip)
    make("tls-rotate", root, ip, ca)
    assert verified(own, ip, trust) and (ca / "server.key").read_bytes() != kept
    # A cut at any moment leaves the old or the new one, and an end leaves nothing.
    # Measured again: the disk of a shared machine is not always as fast as a minute ago.
    needed = []
    for _ in range(5):
        start = time.monotonic()
        make("ca-rotate", root, ip)
        needed.append(time.monotonic() - start)
    whole, seen, step = sorted(needed)[2], set(), 0
    # If it gets slower on the way, the cuts come later until some attempts finish.
    while step < 60 or (len(seen) < 2 and step < 180):
        job = subprocess.Popen([binary, "ca-rotate", root, ip], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        time.sleep(step % 30 / 20 * whole * 2 ** (step // 60))
        job.kill()
        job.wait()
        assert sorted(one.name for one in ca.iterdir()) == [".kahaf-managed", "server.crt", "server.key"]
        ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER).load_cert_chain(trust, ca / "server.key")
        seen.add(trust.read_bytes())
        step += 1
    assert len(seen) > 1
    (ca / "unrelated").touch()
    make("ca-end", root, good=False)
    (ca / "unrelated").unlink()
    # What a cut left of a new authority goes away with it.
    left = root / ".tls.Ab12cd"
    left.mkdir(mode=0o700)
    (left / "server.key").write_bytes(kept)
    make("ca-end", root)
    assert not ca.exists() and not list(root.glob(".tls.*"))
    make("tls-rotate", root, ip, ca)
    assert verified(own, ip, own)
print("PASS own authority: two addresses only, signs both certificates, stays across renewals, ends without a trace, power cuts")
