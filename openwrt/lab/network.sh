#!/usr/bin/env bash
# Invoked by unshare --net. Refuse an existing network, even in CI.
set -euo pipefail
[[ $(readlink /proc/self/ns/net) != "$(readlink /proc/1/ns/net)" ]]
[[ $(ip -o link show | wc -l) == 1 ]]
ip link set lo up
bindings=0 tunnel=0
if [[ ${1:-} == --mode-bindings ]]; then
    bindings=1
    shift
fi
if [[ ${1:-} == --tunnel ]]; then
    tunnel=1
    shift
fi
for i in 1 2; do
    ip tuntap add dev "tap$i" mode tap user "$SUDO_UID"
    if [[ $bindings == 1 && $i == 2 ]]; then
        ip link set tap2 address 02:ab:00:00:00:01
        sysctl -qw net.ipv6.conf.tap2.accept_ra=2 net.ipv6.conf.tap2.autoconf=1 \
            net.ipv6.conf.tap2.addr_gen_mode=0 net.ipv6.conf.tap2.use_tempaddr=0
    else
        ip addr add "10.23.$i.2/24" dev "tap$i"
    fi
    ip link set "tap$i" up
done
# A source-bound customer request targets the actual management IP via eth1.
ip rule add from 10.23.2.2 table 102
ip route add 10.23.2.0/24 dev tap2 table 102
ip route add 10.23.1.1/32 via 10.23.2.1 dev tap2 table 102
# The owner's phone in the tunnel: a link of its own in the first cable. A
# customer sends to the tunnel's address over the second cable.
if (( tunnel )); then
    ip link add link tap1 name tap1.7 type vlan id 7
    ip addr add 10.99.0.2/24 dev tap1.7
    ip link set tap1.7 up
    ip route add 10.99.0.1/32 via 10.23.2.1 dev tap2 table 102
    # A device at home does the same over the first one, outside the tunnel.
    ip rule add from 10.23.1.2 to 10.99.0.1 table 101
    ip route add 10.99.0.1/32 via 10.23.1.1 dev tap1 table 101
fi
if (( bindings )); then
    ip route add 10.23.1.3/32 via 10.23.2.1 dev tap2 table 102
    # One anonymous pipe, two ordered renewal requests. Never evaluate input.
    exec 9> >(
        hook=$(mktemp)
        trap 'rm -f "$hook"' EXIT
        cat >"$hook" <<'HOOK'
#!/bin/sh
set -eu
[ "$1" = bound ] || exit 0
[ "$interface" = tap2 ] && [ "$ip" = 10.23.2.2 ] && [ "$serverid" = 10.23.2.1 ] || exit 1
ip addr replace 10.23.2.2/24 dev tap2
ip route get 10.23.1.1 from 10.23.2.2 | grep 'dev tap2'
HOOK
        chmod 700 "$hook"
        for _ in {1..100}; do
            if [[ $(cat /sys/class/net/tap2/carrier 2>/dev/null) == 1 ]]; then break; fi
            sleep .1
        done
        timeout 55 udhcpc -i tap2 -f -n -q -t 25 -T 2 -s "$hook" </dev/null
        for expected in renew rebind; do
            read -r -t 180 action
            [[ $action == "$expected" ]]
            timeout 20 udhcpc -i tap2 -f -n -q -t 8 -T 2 -s "$hook" </dev/null
        done
    )
else
    ip route get 10.23.1.1 from 10.23.2.2 | grep 'dev tap2'
fi
# Reverse-path filtering must not hide an accidental guest response.
for dev in all tap1 tap2; do
    echo 0 > "/proc/sys/net/ipv4/conf/$dev/rp_filter"
done
exec setpriv --reset-env --reuid "$SUDO_UID" --regid "$SUDO_GID" --init-groups -- "$@"
