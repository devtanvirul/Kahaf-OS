"""Two real UDP streams on documentation addresses in disposable namespaces."""
import selectors
import socket
import sys
import time

mode, direction, expected, ready = sys.argv[1:]
target = float(expected)
pairs = [("192.0.2.2", "198.51.100.2"), ("2001:db8:1::3", "2001:db8:2::2")]
if direction == "down":
    pairs = [(b,a) for a,b in pairs]
if direction == "unlimited":
    pairs = [("198.51.100.2","192.0.2.4"),("2001:db8:2::2","2001:db8:1::4")]
selector = selectors.DefaultSelector()
streams = []
for i, (source, dest) in enumerate(pairs):
    client = socket.socket(socket.AF_INET6 if i else socket.AF_INET, socket.SOCK_DGRAM)
    if mode == "receive":
        client.bind((dest, 40000+i))
        selector.register(client, selectors.EVENT_READ, i)
    else:
        client.bind((source, 0))
        client.connect((dest, 40000+i))
    streams.append(client)

if mode == "receive":
    with open(ready, "x"):
        pass
    assert selector.select(6), "no traffic reached receiver"
    total = [0,0]
    start = time.monotonic()
    end = start+3
    while time.monotonic()<end:
        for key,_ in selector.select(0.05):
            data = key.fileobj.recv(1500)
            if time.monotonic()>=start+0.5:
                total[key.data] += len(data)
    rate = sum(total)*8/2.5e6
    print(f"UDP {direction} {rate:.2f} Mbps, payload bytes {total}",flush=True)
    assert min(total)>20000
    assert (rate>8 if not target else 0.70*target < rate < 1.17*target)
    # Keep both sockets open until the sender finishes, including queued packets.
    time.sleep(1)
else:
    payload = bytes(1000)
    start = time.monotonic()
    for i in range(6400):
        pause = start+i/2000-time.monotonic()
        if pause>0:
            time.sleep(pause)
        streams[i%2].send(payload)
