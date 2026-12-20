#!/usr/bin/env bash
# Invoked by unshare --net. Refuse an existing network, even in CI.
set -euo pipefail
[[ $(readlink /proc/self/ns/net) != "$(readlink /proc/1/ns/net)" ]]
[[ $(ip -o link show | wc -l) == 1 ]]
ip link set lo up
for i in 1 2; do
    ip tuntap add dev "tap$i" mode tap user "$SUDO_UID"
    ip addr add "10.23.$i.2/24" dev "tap$i"
    ip link set "tap$i" up
done
# A source-bound customer request targets the actual management IP via eth1.
ip rule add from 10.23.2.2 table 102
ip route add 10.23.2.0/24 dev tap2 table 102
ip route add 10.23.1.1/32 via 10.23.2.1 dev tap2 table 102
ip route get 10.23.1.1 from 10.23.2.2 | grep 'dev tap2'
# Reverse-path filtering must not hide an accidental guest response.
for dev in all tap1 tap2; do
    echo 0 > "/proc/sys/net/ipv4/conf/$dev/rp_filter"
done
exec setpriv --reset-env --reuid "$SUDO_UID" --regid "$SUDO_GID" --init-groups -- "$@"
