"""Real UDP streams between isolated customer stations and the test uplink."""
import socket
import sys
import time
from pathlib import Path

mode, direction, folder = sys.argv[1:4]
root = Path(folder)
if mode == "verify":
    totals = [int((root / f"{direction}-{i}.bytes").read_text()) for i in range(2)]
    rate = sum(totals)*8/2.5e6
    print(f"UDP {direction} {rate:.2f} Mbps, payload bytes {totals}",flush=True)
    assert min(totals)>20000
    target = {"up":2, "kahaf_up":2, "kahaf_down":4, "translated":2, "refreshed":3, "renewed":6, "down":4, "high":4, "low":4}.get(direction)
    assert (rate>8 if not target else 0.70*target < rate < 1.17*target)
    if direction in ("high","low"):
        preferred = int(direction=="low")
        assert totals[preferred]>1.6*totals[1-preferred]
        assert totals[1-preferred]>180000
    sys.exit(0)

i = int(sys.argv[4])
station = 4 if direction=="unlimited" or (i and direction in ("high","low")) else 2+i
client = f"2001:db8:1::{station}" if i else f"192.0.2.{station}"
server = "2001:db8:2::2" if i else "198.51.100.2"
source, dest = (server, client) if direction in ("down","unlimited","renewed","open_down","kahaf_down") else (client,server)
sock = socket.socket(socket.AF_INET6 if i else socket.AF_INET, socket.SOCK_DGRAM)
# Keep translated and untranslated flows in distinct conntrack entries.
port = {"open_up":41100,"open_down":41200,"kahaf_up":41300,"kahaf_down":41400,
        "translated":41000,"refreshed":42000,"renewed":43000}.get(direction,40000)+i
if mode == "receive":
    sock.bind((dest,port))
    (root / f"{direction}-{i}.ready").touch(exist_ok=False)
    sock.settimeout(6)
    _, remote = sock.recvfrom(1500)
    if direction in ("translated","refreshed","open_up","kahaf_up"):
        assert remote[0]==(source if i else "198.51.100.1")
    total = 0
    start = time.monotonic()
    while time.monotonic()<start+3:
        data = sock.recv(1500)
        if time.monotonic()>=start+0.5:
            total += len(data)
    (root / f"{direction}-{i}.bytes").write_text(str(total))
    time.sleep(1)
else:
    sock.bind((source,0))
    sock.connect((dest,port))
    payload = bytes(1000)
    start = time.monotonic()
    for j in range(3200):
        pause = start+j/1000-time.monotonic()
        if pause>0:
            time.sleep(pause)
        sock.send(payload)
