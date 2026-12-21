"""Keep two IPv4 upload sockets alive across a guarded lab queue rebuild."""
from pathlib import Path
import socket
import sys
import time

root = Path(sys.argv[1])
mode = sys.argv[2]
server = ("198.51.100.2", 44550)
stop = root / "turnover.stop"
sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
deadline = time.monotonic() + 35
if mode == "receive":
    sock.bind(server)
    sock.settimeout(.2)
    (root / "turnover.ready").touch()

    def measure(seconds):
        end = time.monotonic() + seconds
        totals = {2:0, 4:0, 6:0}
        while time.monotonic() < end:
            try:
                data, peer = sock.recvfrom(1500)
            except socket.timeout:
                continue
            assert peer[0] == "198.51.100.1" and len(data) == 1000
            totals[data[0]] += len(data)
        return [n*8/seconds/1e6 for n in totals.values()]

    try:
        sock.settimeout(5)
        sock.recvfrom(1500)
        sock.settimeout(.2)
        measure(.5)
        before = measure(2)
        (root / "turnover.before").touch()
        # The initial lease lifetime is three seconds. Sample beyond it
        # to prove the newer DHCP snapshot extended forwarding.
        measure(1)
        extended = measure(1.5)
        assert 3.5 < extended[1] < 5.85
        print("UDP renewed beyond original deadline", extended, flush=True)
        while not (root / "turnover.changed").exists():
            assert time.monotonic() < deadline
            measure(.1)
        measure(.5)
        after = measure(2)
        print("UDP survivor and expired Mbps", before, after, flush=True)
        assert 1.4 < before[0] < 2.34 and 3.5 < before[1] < 5.85
        assert 2.8 < after[0] < 4.68 and after[1] == 0
        (root / "turnover.expired").touch()
        while not (root / "turnover.reused").exists():
            assert time.monotonic() < deadline
            measure(.1)
        measure(.7)
        shared = measure(2.5)
        print("UDP survivor, stale MAC, new owner Mbps", shared, flush=True)
        assert shared[1] == 0 and min(shared[0],shared[2]) > .5
        assert 2.8 < sum(shared) < 4.68
    finally:
        stop.touch()
else:
    station = int(mode)
    address = 4 if station == 6 else station
    sock.bind((f"192.0.2.{address}", 44550+station))
    payload = bytes([station])*1000
    start = time.monotonic()
    n = 0
    while not stop.exists():
        assert time.monotonic() < deadline
        sock.sendto(payload, server)
        n += 1
        time.sleep(max(0, start+n/1000-time.monotonic()))
    assert n > (1000 if station == 6 else 3000)
