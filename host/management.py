"""The host harness has no non-loopback configuration."""
import ctypes as ct
from pathlib import Path
import socket

lib = ct.CDLL(str(Path(__file__).with_name("libmanagement.so")), use_errno=True)
lib.management_socket.argtypes = [ct.c_char_p, ct.c_char_p, ct.c_char_p, ct.c_int]
lib.management_socket.restype = ct.c_int


def loopback(port):
    if not 0 <= port <= 65535:
        raise ValueError("Invalid port")
    fd = lib.management_socket(b"lo", None, b"127.0.0.1", port)
    if fd < 0:
        raise OSError(ct.get_errno(), "Cannot bind dedicated loopback socket")
    return socket.socket(fileno=fd)
