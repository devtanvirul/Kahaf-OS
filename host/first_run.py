"""One-use, explicitly started loopback setup. Never entered from normal boot."""
import os
import secrets
import time
import worker


class FirstRun:
    def __init__(self, folder):
        self.folder = folder
        self.code = secrets.token_hex(16)
        self.deadline = time.monotonic() + 300
        self.remaining = 5
        self.path = folder / "setup.code"

    def __enter__(self):
        for name in ("state", "billing.db", "admin.verifier"):
            if os.path.lexists(self.folder / name):
                raise ValueError("Existing state requires review")
        fd = os.open(self.path, os.O_CREAT | os.O_EXCL | os.O_WRONLY, 0o600)
        with os.fdopen(fd, "w") as stream:
            stream.write(self.code)
        return self

    def __exit__(self, *_):
        self.path.unlink(missing_ok=True)
        self.code = None

    def submit(self, body):
        if not self.remaining or time.monotonic() >= self.deadline:
            return 410, {}
        if set(body) != {"code", "password"} or not all(isinstance(x, str) for x in body.values()):
            return 400, {}
        if not secrets.compare_digest(body["code"].encode(), self.code.encode()):
            self.remaining -= 1
            return 403, {}
        raw = body["password"].encode()
        if not 12 <= len(raw) <= 256 or b"\0" in raw:
            return 400, {}
        self.remaining = 0
        self.code = None
        self.path.unlink(missing_ok=True)
        try:
            worker.credentials(self.folder, raw, "bootstrap")
        except (ValueError, OSError):
            return 409, {}
        return 201, {}
