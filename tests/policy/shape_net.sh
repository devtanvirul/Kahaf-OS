#!/usr/bin/env bash
# Refuse every namespace except an empty new one. Do not use physical links.
set -euo pipefail
[[ $(readlink /proc/self/ns/net) != "$(readlink /proc/1/ns/net)" ]]
[[ $(ip -o link show | wc -l) == 1 ]]
ip link show lo >/dev/null
dir=$1
declare -a peers=()
cleanup() {
    for pid in "${peers[@]}"; do kill "$pid" 2>/dev/null || true; done
    wait || true
}
trap cleanup EXIT
peer() {
    local n=$1
    shift
    nsenter --net="/proc/${peers[n]}/ns/net" -- "$@"
}
link() {
    local n=$1 dev=$2 net=$3
    unshare --net -- sleep 120 &
    peers[n]=$!
    for _ in {1..100}; do
        [[ $(readlink "/proc/${peers[n]}/ns/net") != "$(readlink /proc/self/ns/net)" ]] && break
        sleep .02
    done
    [[ $(readlink "/proc/${peers[n]}/ns/net") != "$(readlink /proc/self/ns/net)" ]]
    ip link add "$dev" type veth peer name endpoint
    ip link set endpoint netns "${peers[n]}"
    ip link set "$dev" up
    ip addr add "$net.1/24" dev "$dev"
    ip -6 addr add "2001:db8:$n::1/64" dev "$dev" nodad
    peer "$n" ip link set lo up
    peer "$n" ip link set endpoint up
    peer "$n" ip addr add "$net.2/24" dev endpoint
    peer "$n" ip -6 addr add "2001:db8:$n::2/64" dev endpoint nodad
    peer "$n" ip route add default via "$net.1"
    peer "$n" ip -6 route add default via "2001:db8:$n::1"
}
ip link set lo up
sysctl -qw net.ipv4.ip_forward=1 net.ipv6.conf.all.forwarding=1
link 1 labcust 192.0.2
link 2 labwan 198.51.100
link 3 personal 192.0.3
link 4 management 192.0.4
for i in 3 4; do
    peer 1 ip addr add "192.0.2.$i/24" dev endpoint
    peer 1 ip -6 addr add "2001:db8:1::$i/64" dev endpoint nodad
done
independent() {
    for i in 3 4; do
        peer "$i" ping -n -c 2 -W 2 -i .1 198.51.100.2 >/dev/null
        peer "$i" ping -n -c 2 -W 2 -i .1 2001:db8:2::2 >/dev/null
        [[ $(tc qdisc show dev "$([[ $i == 3 ]] && echo personal || echo management)") != *htb* ]]
    done
}
flow() {
    local mode=$1 rate=$2 src=$3 dst=$4 ready="$dir/$1"
    peer "$dst" python3 tests/policy/shape_stream.py receive "$mode" "$rate" "$ready" &
    local listener=$!
    for _ in {1..100}; do [[ -f $ready ]] && break; sleep .02; done
    [[ -f $ready ]]
    peer "$src" python3 tests/policy/shape_stream.py send "$mode" "$rate" "$ready"
    wait "$listener"
}
independent
tc -batch "$dir/batch"
independent
flow up 2 1 2
flow down 4 2 1
flow unlimited 0 2 1
tc -s class show dev labwan
tc -s class show dev labcust
tc qdisc del dev labwan root
tc qdisc del dev labcust root
flow restored 0 1 2
independent
echo "PASS isolated dual-stack shared customer rates, unlimited, independent paths and removal"
