#!/usr/bin/env bash
# Disposable router namespace created by tests/policy.sh. No physical links.
set -euo pipefail
[[ $(readlink /proc/self/ns/net) != "$(readlink /proc/1/ns/net)" ]]
[[ $(ip -o link show | wc -l) == 1 ]]
ip link show lo >/dev/null
records=$1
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
    local n=$1 dev=$2
    unshare --net -- sleep 180 &
    peers[n]=$!
    for _ in {1..100}; do
        [[ $(readlink "/proc/${peers[n]}/ns/net") != "$(readlink /proc/self/ns/net)" ]] && break
        sleep .02
    done
    [[ $(readlink "/proc/${peers[n]}/ns/net") != "$(readlink /proc/self/ns/net)" ]]
    ip link add "$dev" type veth peer name endpoint
    ip link set endpoint address "02:00:00:00:00:0$n"
    ip link set endpoint netns "${peers[n]}"
    ip addr add "192.0.$n.1/24" dev "$dev"
    ip -6 addr add "fd09:$n::1/64" dev "$dev" nodad
    ip link set "$dev" up
    peer "$n" ip link set lo up
    peer "$n" ip link set endpoint up
    peer "$n" ip addr add "192.0.$n.2/24" dev endpoint
    peer "$n" ip -6 addr add "fd09:$n::2/64" dev endpoint nodad
    peer "$n" ip route add default via "192.0.$n.1"
    peer "$n" ip -6 route add default via "fd09:$n::1"
}
ip link set lo up
sysctl -qw net.ipv4.ip_forward=1 net.ipv6.conf.all.forwarding=1
for n in {1..6}; do link "$n" "cust$n"; done
link 7 personal
link 8 management
link 9 uplink
peer 9 ip addr add 192.0.9.3/24 dev endpoint
peer 9 ip -6 addr add fd09:9::3/64 dev endpoint nodad

# Each test has a positive baseline. ping exit 2 (local error) is never a denial.
probe() {
    local src=$1 subnet=$2 end=$3 expected=$4 target rc
    for target in "192.0.$subnet.$end" "fd09:$subnet::$end"; do
        # Cold IPv6 neighbor discovery can exceed the short denial timeout.
        # Retry only a positive baseline, never a denial or a local error.
        for attempt in 1 2 3; do
            rc=0
            peer "$src" ping -n -c 1 -W 0.5 "$target" >/dev/null || rc=$?
            [[ $stage == baseline && $expected == 0 && $rc == 1 ]] || break
            sleep 1
        done
        if [[ $rc != "$expected" ]]; then
            echo "FAIL $stage client $src to $target got $rc expected $expected" >&2
            ip -br addr >&2
            ip -6 route >&2
            ip -6 neigh >&2
            peer "$src" ip -6 route >&2
            peer "$subnet" ip -6 route >&2
            nft list ruleset >&2
            exit 1
        fi
    done
}
independent() {
    probe 7 9 2 0
    probe 8 9 2 0
}
# Allow link-local DAD to settle before testing routed IPv6.
stage=baseline
sleep 3
for n in {1..6}; do
    probe "$n" 9 2 0
    probe "$n" 9 3 0
    probe "$n" 8 2 0
done
independent
nft -f - <<'RULES'
table inet kahaf_lab {
    set internet { type ether_addr; }
    set notice { type ether_addr; }
    set return_internet { type ifname; }
    set return_notice { type ifname; }
    counter denied_upload { }
    counter denied_download { }
    chain operating_mode { }
    chain input {
        type filter hook input priority filter; policy accept;
        iifname "cust*" meta l4proto tcp reject with tcp reset
    }
    chain forward {
        type filter hook forward priority filter; policy accept;
        iifname "cust*" oifname "uplink" jump operating_mode
        iifname "cust*" oifname "uplink" ether saddr @internet counter accept
        iifname "cust*" oifname "uplink" ether saddr @notice ip daddr 192.0.9.3 counter accept
        iifname "cust*" oifname "uplink" ether saddr @notice ip6 daddr fd09:9::3 counter accept
        iifname "cust*" meta l4proto tcp counter reject with tcp reset
        iifname "cust*" meta l4proto udp counter name denied_upload drop
        iifname "cust*" counter drop
        iifname "uplink" oifname "cust*" meta l4proto { tcp, udp } ct direction reply jump operating_mode
        iifname "uplink" oifname @return_internet meta l4proto { tcp, udp } ct direction reply accept
        iifname "uplink" oifname @return_notice ip saddr 192.0.9.3 meta l4proto { tcp, udp } ct direction reply accept
        iifname "uplink" oifname @return_notice ip6 saddr fd09:9::3 meta l4proto { tcp, udp } ct direction reply accept
        iifname "uplink" oifname "cust*" meta l4proto udp counter name denied_download drop
        iifname "uplink" oifname "cust*" meta l4proto tcp counter reject with tcp reset
    }
}
RULES
# Empty policy must deny customer forwarding without denying the other paths.
stage=empty
probe 6 9 2 1
independent
publish_decisions() {
    local stage=$1 batch count name mac mode group
    batch=$'flush set inet kahaf_lab internet\nflush set inet kahaf_lab notice\n'
    batch+=$'flush set inet kahaf_lab return_internet\nflush set inet kahaf_lab return_notice\n'
    count=0
    while read -r name mac mode; do
        [[ $name == "$stage" ]] || continue
        count=$((count+1))
        [[ $mac == "02:00:00:00:00:0$count" ]]
        case "$mode" in
            allow|grace) group=internet ;;
            notice) group=notice ;;
            deny) continue ;;
            *) exit 1 ;;
        esac
        batch+="add element inet kahaf_lab $group { $mac }"$'\n'
        # Each lab veth represents one device. Do not infer identity this
        # way on shared customer links.
        batch+="add element inet kahaf_lab return_$group { \"cust$count\" }"$'\n'
    done <"$records"
    [[ $count == 6 ]]
    nft -f - <<<"$batch"
}
for stage in initial cutoff renewed; do
    publish_decisions "$stage"
    independent
    if [[ $stage == initial ]]; then
        for n in 1 2; do probe "$n" 9 2 1; probe "$n" 9 3 1; done
        for n in 4 5 6; do probe "$n" 9 2 0; done
        for n in {1..6}; do probe "$n" 8 2 1; done
        probe 6 7 2 1
    else
        probe 4 9 2 1
        probe 4 9 3 0
    fi
    if [[ $stage == renewed ]]; then probe 3 9 2 0; else probe 3 9 2 1; fi
    probe 3 9 3 0
    echo "PASS $stage IPv4 and IPv6 forwarding with personal and management paths"
done

# Only customer-to-uplink forwarding reaches the mode chain. Never flush
# management isolation or replace the underlying registry decisions.
open_mode='add rule inet kahaf_lab operating_mode counter accept'
kahaf_mode='flush chain inet kahaf_lab operating_mode'
reject_transition() {
    # A valid first operation and an invalid second operation must roll back together.
    if printf '%s\n' "$1" 'flush chain inet kahaf_lab absent_chain' | nft -f - 2>"$records.error"; then
        echo "unexpected partial transition" >&2
        exit 1
    fi
    grep -q 'absent_chain' "$records.error"
}
stage=failed-openwrt
reject_transition "$open_mode"
probe 1 9 2 1
independent
stage=openwrt
nft -f - <<<"$open_mode"
for n in {1..6}; do probe "$n" 9 2 0; done
probe 1 8 2 1
probe 2 7 2 1
independent
stage=failed-kahaf
reject_transition "$kahaf_mode"
probe 1 9 2 0
probe 4 9 2 0
independent
stage=restored
nft -f - <<<"$kahaf_mode"
for n in 1 2 4; do probe "$n" 9 2 1; done
for n in 3 5 6; do probe "$n" 9 2 0; done
probe 4 9 3 0
probe 1 8 2 1
probe 2 7 2 1
independent
echo "PASS dual-stack mode switch, failed transactions, restored customer policy and isolated paths"

# Replay the fixture's real grace, expiry and payment sequence. Neither a
# registry refresh nor a rejected switch may bypass the active mode.
stage=tcp
publish_decisions initial
coproc STREAMS { python3 -I tests/policy/mode_tcp.py "${peers[@]}"; }
worker=$STREAMS_PID
exec {events}<&"${STREAMS[0]}" {actions}>&"${STREAMS[1]}"
for step in open cutoff renewed rejected restore reopen reapply; do
    read -r -t 15 event <&"$events"
    [[ $event == "$step" ]]
    case $step in
        open|reopen) nft -f - <<<"$open_mode" ;;
        cutoff|renewed) publish_decisions "$step" ;;
        rejected) reject_transition "$kahaf_mode" ;;
        restore|reapply) nft -f - <<<"$kahaf_mode" ;;
    esac
    printf '%s\n' "$step" >&"$actions"
done
read -r -t 15 event <&"$events"
[[ $event == complete ]]
wait "$worker"
# Six revoked sockets send one probe each way on two restores. Four
# additional inbound probes have no preceding customer datagram.
for counter in denied_upload denied_download; do
    expected=12
    if [[ $counter == denied_download ]]; then expected=16; fi
    nft -j list counter inet kahaf_lab "$counter" | python3 -I -c '
import json,sys
values=[e["counter"]["packets"] for e in json.load(sys.stdin)["nftables"] if "counter" in e]
assert values==[int(sys.argv[1])],values' "$expected"
done
echo "PASS dual-stack UDP revoked uploads and stale replies, clean reopen and second restore"
echo "PASS established dual-stack mode TCP, bidirectional resets, renewed and expired decisions, protected management and recovery"
