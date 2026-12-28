"""Packaged panel with real speeds. Started by live_panel.sh.

This namespace is the router. The owner's computer, the customers and the
internet are peers. Every customer device is an interface of its own with its
registered MAC address. The rows are made up and removed afterwards.
"""
import os
from pathlib import Path
import secrets
import shutil
import socket
import sqlite3
import subprocess
import sys
import time

build = Path(sys.argv[1])
COUNT = int(os.environ.get("CUSTOMERS", "62"))  # Fewer only for measurements.
SPEED = """
import selectors, socket, sys, time
# Sends to each target at its own rate: "address:kilobit per second[:interface]".
# The rate counts IP packets, as the router does.
flows = []
for one in sys.argv[2:]:
    host, rate, *link = one.split("|")
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    if link: s.setsockopt(socket.SOL_SOCKET, socket.SO_BINDTODEVICE, link[0].encode())
    flows.append([s, (host, 7000), float(rate) * 1000 / 8, 0.0])
size, begin = int(sys.argv[1]), time.monotonic()
while True:
    now = time.monotonic() - begin
    for flow in flows:
        while flow[3] + size + 28 <= flow[2] * now:
            try: flow[0].sendto(bytes(size), flow[1])
            except OSError: pass
            flow[3] += size + 28
    time.sleep(.02)
"""
SINK = """
import socket
s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
s.bind(("0.0.0.0", 7000))
print("ready", flush=True)
while True: s.recv(65535)
"""
# The collector refuses the account "nobody", because its privileged half uses it.
uid, gid = (int(v) or 41873 for v in sys.argv[2:4])
if socket.if_nameindex() != [(1, "lo")] or os.readlink("/proc/self/ns/net") == sys.argv[4]:
    raise RuntimeError("Expected an empty disposable network namespace")
lab = build / "lab"
runtime, state, home = lab / "run", lab / "state", build / "home"
home.mkdir()
for path in (lab, home):
    os.chown(path, uid, gid)
env = {**os.environ, "HOME": str(home), "TZ": "BDT-6"}
user = dict(user=uid, group=gid, extra_groups=[], env=env)
password = secrets.token_hex(16)
processes = []


def ip(*args, ns=None):
    enter = ["nsenter", "-t", str(ns.pid), "-n"] if ns else []
    subprocess.run([*enter, "ip", *map(str, args)], check=True, timeout=10)


def peer():
    ns = subprocess.Popen(["unshare", "--net", "sh", "-c", "echo ready; exec sleep 100000"], stdout=subprocess.PIPE)
    processes.append(ns)
    assert ns.stdout.readline() == b"ready\n"
    ip("link", "set", "lo", "up", ns=ns)
    return ns


def inside(ns, *args, **kw):
    p = subprocess.Popen(["nsenter", "-t", str(ns.pid), "-n", *map(str, args)], **kw)
    processes.append(p)
    return p


def background(*args, **kw):
    p = subprocess.Popen(list(map(str, args)), stdin=subprocess.DEVNULL, **kw)
    processes.append(p)
    return p


def until(check, what, seconds=20):
    end = time.monotonic() + seconds
    while not check():
        assert time.monotonic() < end, what
        time.sleep(.1)


def day(back):
    return int(time.strftime("%Y%m%d", time.gmtime(time.time() + 21600 - 86400 * back)))


def history():
    """Older days, so that the reports have something to show."""
    with sqlite3.connect(state / "billing.db") as conn:
        devices = conn.execute("SELECT id,owner FROM device WHERE mac IS NOT NULL").fetchall()
    conn.close()
    with sqlite3.connect(state / "usage.db", timeout=10) as conn:
        for back in range(1, 60):
            sums = {}
            for device, owner in devices:
                down = (owner * 7919 + device * 104729 + back * 31337) % 2900 * 10**6
                up = down // 9
                conn.execute("INSERT OR IGNORE INTO usage_daily VALUES(?,?,?,?,?)", (day(back), owner, device, up, down))
                sums[owner] = [a + b for a, b in zip(sums.get(owner, (0, 0)), (up, down))]
            conn.executemany("INSERT OR IGNORE INTO usage_daily VALUES(?,?,0,?,?)", [(day(back), o, *v) for o, v in sums.items()])
    conn.close()


def helper():
    """The root helper with stand-ins for uci and the programs of the router."""
    for name in ("values", "init", "uci-root", "uci-root/config", "uci-root/staged"):
        (build / name).mkdir()
    fake = Path(__file__).resolve().parent / "fake_uci.py"
    (build / "uci").write_text(f"""#!/bin/sh
[ "$1" = -q ] && shift
case "$*" in *wireless*|*dhcp*|*firewall*|*network.*|*' network'|batch) exec {sys.executable} -I {fake} {build}/uci-root "$@" ;; esac
case "$1" in
get) cat {build}/values/"$2" 2>/dev/null ;;
set) echo "${{2#*=}}" >{build}/values/"${{2%%=*}}" ;;
esac
""")
    for name in ("init/kahaf-traffic", "init/kahaf-portal", "init/kahaf-policy", "init/kahaf-ports", "init/dnsmasq", "init/firewall", "init/network", "wifi", "tc", "reboot"):
        (build / name).write_text("#!/bin/sh\nexit 0\n")
        (build / name).chmod(0o755)
    (build / "uci").chmod(0o755)
    for key, value in {"management": "management", "customer": "customer", "customer_address": "10.66.0.1", "network": "1",
                       "traffic": "1", "portal": "1", "policy": "1"}.items():
        (build / "values" / f"kahaf.main.{key}").write_text(value + "\n")
    config = build / "uci-root/config"
    (config / "wireless").write_text("""config wifi-device 'radio0'
\toption band '2g'
\toption channel 'auto'
\toption htmode 'HE20'

config wifi-device 'radio1'
\toption band '5g'
\toption channel '36'
\toption htmode 'HE80'

config wifi-iface 'shop'
\toption device 'radio0'
\toption network 'clients'
\toption mode 'ap'
\toption ssid 'Kahaf Net'
\toption encryption 'psk2'
\toption key 'synthetic-key'

config wifi-iface 'fast'
\toption device 'radio1'
\toption network 'clients'
\toption mode 'ap'
\toption ssid 'Kahaf Net 5G'
\toption encryption 'psk2'
\toption key 'synthetic-key'

""")
    (config / "network").write_text("""config interface 'personal'
\toption device 'management'

config interface 'clients'
\toption device 'customer'
\toption ipaddr '10.66.0.1'
\toption netmask '255.255.254.0'

config interface 'wan'
\toption device 'wan'
\toption proto 'dhcp'

""")
    (config / "dhcp").write_text("""config dhcp 'clients'
\toption interface 'clients'
\toption start '20'
\toption limit '300'
\toption leasetime '2h'

""")
    (config / "firewall").write_text("""config zone
\toption name 'lan'
\tlist network 'personal'

config zone
\toption name 'wan'
\tlist network 'wan'

""")
    background(build / "control-helper", state, env=env)


def start():
    """The router with all services. Returns the peers."""
    subprocess.run(["mount", "-t", "sysfs", "sysfs", "/sys"], check=True, timeout=5)
    root = build / "root"
    (root / "tmp/sysinfo").mkdir(parents=True)
    (root / "etc").mkdir()
    (root / "proc").symlink_to("/proc")
    # No machine for tests has sockets. These are files, but the bytes and links are real.
    devices = root / "sys/class/net"
    devices.mkdir(parents=True)
    for name in ("management", "customer"):
        (devices / name).symlink_to("/sys/class/net/" + name)
    for name, carrier, speed in (("lan1", 1, 1000), ("lan2", 1, 100), ("lan3", 0, -1), ("lan4", 1, 1000), ("wan", 1, 1000)):
        (devices / name).mkdir()
        for file, text in (("type", 1), ("uevent", "DEVTYPE=dsa"), ("carrier", carrier), ("speed", speed), ("duplex", "full"), ("operstate", "up" if carrier else "down")):
            (devices / name / file).write_text(f"{text}\n")
    (devices / "wan/statistics").symlink_to("/sys/class/net/wan/statistics")
    (root / "tmp/sysinfo/model").write_text("Cudy WR3000S v1\n")
    (root / "etc/openwrt_release").write_text("DISTRIB_DESCRIPTION='OpenWrt 25.12.6 r33311'\n")
    ip("link", "set", "lo", "up")
    admin, clients, net = peer(), peer(), peer()
    ip("link", "add", "name", "management", "type", "veth", "peer", "name", "eth0", "netns", admin.pid)
    ip("link", "add", "name", "wan", "type", "veth", "peer", "name", "eth0", "netns", net.pid)
    ip("link", "add", "name", "lan2", "type", "veth", "peer", "name", "eth0", "netns", clients.pid)
    ip("link", "add", "name", "customer", "type", "bridge")
    ip("link", "set", "lan2", "master", "customer")
    for name, address in (("management", "192.168.1.1/24"), ("wan", "192.0.2.1/24"), ("customer", "10.66.0.1/23")):
        ip("addr", "add", address, "dev", name)
        ip("link", "set", name, "up")
    ip("link", "set", "lan2", "up")
    for ns, address in ((admin, "192.168.1.10/24"), (net, "192.0.2.2/24")):
        ip("addr", "add", address, "dev", "eth0", ns=ns)
        ip("link", "set", "eth0", "up", ns=ns)
    ip("link", "set", "eth0", "up", ns=clients)
    ip("route", "add", "default", "via", "192.0.2.1", ns=net)
    ip("route", "add", "default", "via", "192.0.2.2", "dev", "wan")  # How the panel finds the internet line.
    Path("/proc/sys/net/ipv4/ip_forward").write_text("1")
    subprocess.run(["nsenter", "-t", str(clients.pid), "-n", "sh", "-c",
                    "cd /proc/sys/net/ipv4/conf/all; echo 1 >arp_ignore; echo 2 >arp_announce; echo 0 >rp_filter; echo 0 >../default/rp_filter"], check=True)
    secret = home / "password"
    secret.write_text(password)
    os.chown(secret, uid, gid)
    secret.chmod(0o600)
    subprocess.run(["mkdir", "-m", "700", runtime], check=True, **user)
    subprocess.run([build / "admin", "bootstrap", lab], input=password.encode(), check=True, **user)
    subprocess.run([build / "admin", "tls-init", lab, "192.168.1.1"], check=True, **user)
    subprocess.run([build / "customers", state / "billing.db", str(COUNT)], check=True, **user)
    return admin, clients, net


def device(ns, number, mac, name):
    """One customer device with a lease."""
    link, address = f"d{number}", f"10.66.{1 if number > 200 else 0}.{number % 200 + 20}"
    ip("link", "add", "link", "eth0", "name", link, "address", mac, "type", "macvlan", "mode", "bridge", ns=ns)
    ip("addr", "add", address + "/23", "dev", link, ns=ns)
    ip("link", "set", link, "up", ns=ns)
    ip("route", "add", "192.0.2.0/24", "via", "10.66.0.1", "dev", link, "metric", number + 1, ns=ns)
    with (build / "leases").open("a") as leases:
        leases.write(f"{int(time.time()) + 7200} {mac.lower()} {address} {name} *\n")
    return link, address


def services():
    background(build / "billing", "service", state, runtime, "management", "customer", "-", **user)
    until((runtime / "control.sock").exists, "the writer")
    background(build / "httpsd", "management", "customer", "192.168.1.1", **user)
    background(build / "traffic", "customer", state, runtime, env=env)
    until((state / "usage.db").exists, "the collector")
    background(build / "portal", "customer", "management", "10.66.0.1", "8080", build / "leases", state, **user)


def lines():
    """Which customers are online and how fast, in kilobit per second: down, up."""
    with sqlite3.connect(state / "billing.db") as conn:
        rows = conn.execute("SELECT owner,min(id),mac FROM device WHERE mac IS NOT NULL GROUP BY owner ORDER BY owner").fetchall()
    conn.close()
    plan = {}
    for owner, _, mac in rows:
        if owner % 4 == 0 or owner % 16 in (8, 9):
            continue  # Not here, blocked or expired.
        plan[owner] = (":".join(mac[i:i + 2] for i in range(0, 12, 2)), owner * 37 % 23 * 90 if owner % 3 else 0, owner % 7 * 25)
    return plan


def crowd(clients, net, plan):
    (build / "leases").touch()
    names = ("Redmi-Note-12", "Galaxy-A15", "DESKTOP-PC", "TL-WR840N", "vivo-Y27", "iPhone")
    links = {owner: device(clients, i + 1, mac, names[owner % 6]) for i, (owner, (mac, _, _)) in enumerate(plan.items())}
    for i, name in ((201, "Infinix-Hot"), (202, "Smart-TV")):
        links[-i] = device(clients, i, f"02:ff:00:00:00:{i - 200:02x}", name)
    # Everybody says something first, so that the router knows them.
    subprocess.run(["nsenter", "-t", str(clients.pid), "-n", sys.executable, "-c", "import socket, sys\n"
                    "for one in sys.argv[1:]:\n s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)\n"
                    " s.setsockopt(socket.SOL_SOCKET, socket.SO_BINDTODEVICE, one.encode())\n s.sendto(b'x', ('192.0.2.2', 7000))",
                    *(link for link, _ in links.values())], check=True, timeout=20)
    return links


def traffic(clients, net, plan, links, size=1172):
    for ns in (clients, net):
        assert inside(ns, sys.executable, "-c", SINK, stdout=subprocess.PIPE).stdout.readline() == b"ready\n"
    down = [f"{links[o][1]}|{rate}" for o, (_, rate, _) in plan.items() if rate]
    up = [f"192.0.2.2|{rate}|{links[o][0]}" for o, (_, _, rate) in plan.items() if rate]
    return inside(net, sys.executable, "-c", SPEED, size, *down), inside(clients, sys.executable, "-c", SPEED, size, *up)


try:
    admin, clients, net = start()
    if (build / "control-helper").exists():
        helper()
    plan = lines()
    links = crowd(clients, net, plan)
    services()
    history()
    senders = traffic(clients, net, plan, links)
    if sys.argv[5] == "serve":
        (build / "ready").write_text(f"{admin.pid} {clients.pid} {net.pid}\n")
        print("ready", flush=True)
        while not (build / "stop").exists():
            time.sleep(1)
        sys.exit()
    if sys.argv[5] == "app":
        import mobile_checks as checks
    else:
        import live_checks as checks
    checks.run(globals())
finally:
    for p in reversed(processes):
        if p.poll() is None:
            p.kill()
            p.wait(timeout=5)
    if sys.argv[5] != "serve":
        for name in ("values", "init", "uci-root", "keep", "control", "root", "fake"):
            shutil.rmtree(build / name, ignore_errors=True)
