"""Common timing instrumentation for the sanitizer build only."""
from contextlib import contextmanager
import os
import time


@contextmanager
def login_window(channel):
    # Instrumented ARM64 password verification can outlast the host harness.
    # Keep the release deadline and restore it before any non-login operation.
    previous = channel.gettimeout()
    if os.environ.get("SANITIZE") == "1":
        channel.settimeout(15)
    start = time.monotonic()
    try:
        yield
    finally:
        print(f"worker login elapsed={time.monotonic()-start:.3f}s", flush=True)
        if channel.fileno() >= 0:
            channel.settimeout(previous)
