"""Private test client for a real isolated payment worker. Never served over HTTP."""
import os
import pathlib
import secrets
import socket
import struct
import subprocess
import sys
import time

root = pathlib.Path(sys.argv[1])
state = root / "portal-admin"
secret_path = state / "test-secret"
assert os.geteuid() and os.getegid()
if sys.argv[2] == "init":
    secret = secrets.token_hex(24).encode()
    fd = os.open(secret_path, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
    with os.fdopen(fd,"wb") as f:
        f.write(secret)
    subprocess.run([root / "portal_admin_init", state],input=secret,check=True,timeout=10)
    sys.exit(0)
assert sys.argv[2] == "publish"
secret = secret_path.read_bytes()

def exchange(packet, size):
    with socket.socket(socket.AF_UNIX,socket.SOCK_SEQPACKET) as sock:
        sock.settimeout(5)
        sock.connect(str(state / "run/control.sock"))
        pid,uid,gid = struct.unpack("iII",sock.getsockopt(socket.SOL_SOCKET,socket.SO_PEERCRED,12))
        assert pid>0 and (uid,gid)==(os.geteuid(),os.getegid())
        sock.sendall(packet)
        result = sock.recv(212)
        assert len(result)==size+1 and result[0]==0
        return result[1:]

for _ in range(100):
    try:
        ticket = exchange(b"\x01\x01"+secret,64)
        break
    except (FileNotFoundError,ConnectionRefusedError):
        time.sleep(.05)
else:
    raise AssertionError("writer startup")
payload = bytearray()
revision = total = 0
while not total or len(payload)<total:
    reply=exchange(b"\x01\x16"+ticket+struct.pack(">QH",revision,len(payload)),210)
    rev,size=struct.unpack(">QH",reply[:10])
    assert rev>0 and 0<size<=5150 and (not revision or (rev,size)==(revision,total))
    revision,total=rev,size
    payload.extend(reply[10:10+min(200,total-len(payload))])
fields=payload.decode().split("\x1f")
fields[0]="লাইভ ল্যাব নেট"
fields[4]="আপডেট বার্তা {name}\nবিল {bill}"
fields[6]="নতুন মেয়াদ {date}"
body="\x1f".join(fields).encode()
handle=bytes(16)
for offset in range(0,len(body),192):
    chunk=body[offset:offset+192]
    handle=exchange(b"\x01\x17"+ticket+struct.pack(">QHB",revision,offset,offset+len(chunk)==len(body))+handle+chunk,16)
assert exchange(b"\x01\x18"+ticket+handle,8)==struct.pack(">Q",revision+1)
frame=subprocess.check_output([root / "portal_publish","export"],cwd=state,timeout=10)
assert frame==struct.pack(">QH",revision+1,len(body))+body
sys.stdout.buffer.write(frame)
