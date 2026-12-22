#!/usr/bin/env bash
# Refuse every namespace except an empty new one. Do not use physical links.
set -Eeuo pipefail
[[ $(readlink /proc/self/ns/net) != "$(readlink /proc/1/ns/net)" ]]
[[ $(ip -o link show | wc -l) == 1 ]]
ip link show lo >/dev/null
dir=$1
declare -a peers=()
cleanup() {
    if [[ -n ${client_pid:-} ]]; then kill "$client_pid" 2>/dev/null || true; fi
    if [[ -n ${driver_pid:-} ]]; then kill "$driver_pid" 2>/dev/null || true; fi
    if [[ -n ${portal_pid:-} ]]; then kill "$portal_pid" 2>/dev/null || true; fi
    if [[ -n ${writer_pid:-} ]]; then
        kill "$writer_pid" 2>/dev/null || true
        wait "$writer_pid" 2>/dev/null || true
    fi
    if [[ -n ${admin_dir:-} ]]; then
        rm -rf -- "$admin_dir"
        chmod 700 "$dir"
    fi
    for pid in "${peers[@]}"; do kill "$pid" 2>/dev/null || true; done
    wait || true
}
trap cleanup EXIT
trap 'echo "shape check failed at line $LINENO" >&2; nft list ruleset >&2; tc -s class show dev labwan >&2; tc -s class show dev labcust >&2; ip neigh >&2' ERR
peer() {
    local n=$1
    shift
    nsenter --net="/proc/${peers[n]}/ns/net" -- "$@"
}
link() {
    local n=$1 dev=$2 net=$3
    unshare --net -- sleep infinity &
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
# The first peer is a transparent switch. Put three separately addressed
# customer stations behind it and retain distinct station MAC addresses.
peer 1 ip addr flush dev endpoint
peer 1 ip link add brtest type bridge mcast_snooping 0
peer 1 ip link set endpoint master brtest
peer 1 ip link set brtest up
for i in 2 3 4; do
    n=$((i+3))
    unshare --net -- sleep infinity &
    peers[n]=$!
    for _ in {1..100}; do
        [[ $(readlink "/proc/${peers[n]}/ns/net") != "$(readlink /proc/self/ns/net)" ]] && break
        sleep .02
    done
    [[ $(readlink "/proc/${peers[n]}/ns/net") != "$(readlink /proc/self/ns/net)" ]]
    ip link add "port$i" type veth peer name station
    ip link set "port$i" netns "${peers[1]}"
    peer 1 ip link set "port$i" master brtest
    peer 1 ip link set "port$i" up
    ip link set station address "02:ab:00:00:00:0$((i-1))"
    ip link set station netns "${peers[n]}"
    peer "$n" ip link set lo up
    peer "$n" ip link set station up
    peer "$n" ip addr add "192.0.2.$i/24" dev station
    peer "$n" ip -6 addr add "2001:db8:1::$i/64" dev station nodad
    peer "$n" ip route add default via 192.0.2.1
    peer "$n" ip -6 route add default via 2001:db8:1::1
    peer "$n" ping -n -c 2 -W 2 -i .1 198.51.100.2 >/dev/null
    peer "$n" ping -n -c 2 -W 2 -i .1 2001:db8:2::2 >/dev/null
done
independent() {
    for i in 3 4; do
        peer "$i" ping -n -c 2 -W 2 -i .1 198.51.100.2 >/dev/null
        peer "$i" ping -n -c 2 -W 2 -i .1 2001:db8:2::2 >/dev/null
        [[ $(tc qdisc show dev "$([[ $i == 3 ]] && echo personal || echo management)") != *htb* ]]
    done
}
flow() {
    local mode=$1 i j script=tests/policy/shape_stream.py
    local -a src=(5 6) dst=(2 2) children=()
    case "$mode" in
        down|renewed|open_down|kahaf_down) src=(2 2); dst=(5 6);;
        unlimited) src=(2 2); dst=(7 7);;
        high|low) src=(5 7);;
    esac
    for i in 0 1; do
        peer "${dst[i]}" python3 "$script" receive "$mode" "$dir" "$i" &
        children+=("$!")
    done
    for j in {1..100}; do
        [[ -f $dir/$mode-0.ready && -f $dir/$mode-1.ready ]] && break
        sleep .02
    done
    [[ -f $dir/$mode-0.ready && -f $dir/$mode-1.ready ]]
    for i in 0 1; do
        peer "${src[i]}" python3 "$script" send "$mode" "$dir" "$i" &
        children+=("$!")
    done
    for j in "${children[@]}"; do wait "$j"; done
    python3 "$script" verify "$mode" "$dir"
}
independent
# The test namespace pre-validates the Ethernet and IPv4 pair before HTTP.
# No untrusted HTTP data is used to determine which account may be read.
nft -f - <<'RULES'
table inet labportal {
    chain input_gate {
        type filter hook input priority -10; policy accept;
        iifname "labcust" ip saddr 192.0.2.2 ether saddr 02:ab:00:00:00:01 tcp dport 8080 accept
        iifname "labcust" ip saddr 192.0.2.3 ether saddr 02:ab:00:00:00:02 tcp dport 8080 accept
        iifname "labcust" ip saddr 192.0.2.4 ether saddr 02:ab:00:00:00:03 tcp dport 8080 accept
        tcp dport 8080 reject with tcp reset
    }
}
RULES
portal_source="$PWD/host/portal_lab.py"
start_portal() {
    (
        cd "$dir/portal"
        exec setpriv --reuid="$SUDO_UID" --regid="$SUDO_GID" --clear-groups --no-new-privs \
            python3 -I "$portal_source" ./portal_worker
    ) &
    portal_pid=$!
}
stop_portal() {
    kill "$portal_pid"
    wait "$portal_pid" || [[ $? == 143 ]]
    portal_pid=
}
start_portal
proof=$(peer 5 python3 tests/policy/portal_client.py before-publish)
peer 6 python3 tests/policy/portal_client.py expired
# Separate Unix identities inside the disposable namespace. Only the settings
# frame crosses the pipe; the customer UID cannot traverse the admin directory.
[[ "$SUDO_UID" != 65534 && "$SUDO_GID" != 65534 ]]
admin_dir="$dir/portal-admin"
chmod 711 "$dir"
mkdir -m 700 "$admin_dir" "$admin_dir/run"
cp "$dir/portal/portal-lab.db" "$admin_dir/payments-lab.db"
chmod 600 "$admin_dir/payments-lab.db"
chown -R 65534:65534 "$admin_dir"
as_admin() {
    setpriv --reuid=65534 --regid=65534 --clear-groups --no-new-privs "$@"
}
as_customer() {
    setpriv --reuid="$SUDO_UID" --regid="$SUDO_GID" --clear-groups --no-new-privs "$@"
}
as_admin python3 -I "$dir/portal_admin.py" "$dir" init
setpriv --reuid=65534 --regid=65534 --clear-groups --no-new-privs "$dir/portal_admin_writer" --isolated-writer "$admin_dir" "$admin_dir/run" &
writer_pid=$!
as_customer test ! -r "$admin_dir/admin.verifier"
as_customer test ! -r "$admin_dir/payments-lab.db"
as_admin test ! -r "$dir/portal/portal-lab.db"
as_admin python3 -I "$dir/portal_admin.py" "$dir" publish | (
    cd "$dir/portal"
    as_customer ./portal_publish import
)
kill -0 "$writer_pid"
peer 5 python3 tests/policy/portal_client.py published "$proof"
peer 6 python3 tests/policy/portal_client.py published-expired
stop_portal
start_portal
peer 5 python3 tests/policy/portal_client.py restarted
kill "$writer_pid"
wait "$writer_pid"
writer_pid=
rm -rf -- "$admin_dir"
admin_dir=
chmod 700 "$dir"
echo "PASS authenticated concurrent portal publication, UID separation and restart"

peer 7 python3 tests/policy/portal_client.py free
for n in 2 3 4; do peer "$n" python3 tests/policy/portal_client.py denied; done
independent
# Keep the same HTTP process alive to distinguish isolation from shutdown.
portal_closed() {
    kill -0 "$portal_pid"
    for n in 5 6 7 2 3 4; do peer "$n" python3 tests/policy/portal_client.py refused; done
    nft list chain inet portal_pause gate | grep -Eq 'counter packets ([3-9]|[1-9][0-9]+) '
}
portal_active() {
    peer 5 python3 tests/policy/portal_client.py restarted
    peer 6 python3 tests/policy/portal_client.py published-expired
    peer 7 python3 tests/policy/portal_client.py free
    for n in 2 3 4; do peer "$n" python3 tests/policy/portal_client.py denied; done
}
echo "PASS isolated portal identity, grace acknowledgment, replay, expiry, bypass and denial"
tc -batch "$dir/batch"
independent
flow up
flow down
flow unlimited
nft -c -f "$dir/classifier"
nft -f "$dir/classifier"
independent
flow translated
tc -s qdisc show dev labwan
# A station cannot borrow another device's address. Exercise only the
# unassigned address on this disposable bridge and prove recovery.
peer 5 ping -n -I 192.0.2.2 -c 2 -W 2 -i .1 198.51.100.2
peer 5 ip addr add 192.0.2.55/32 dev station
rc=0
peer 5 ping -n -I 192.0.2.55 -c 1 -W 1 198.51.100.2 >/dev/null || rc=$?
[[ $rc == 1 ]]
nft list chain inet labshape classify | grep -Eq "counter packets [1-9][0-9]* bytes [0-9]+ drop"
peer 5 ip addr del 192.0.2.55/32 dev station
peer 5 ip route get 198.51.100.2
peer 5 ping -n -I 192.0.2.2 -c 2 -W 2 -i .1 198.51.100.2
hold_customers() {
# Block only the customer forwarding path while changing non-atomic tc
# state. A failed update must leave the guard installed until recovery.
nft -f - <<'RULES'
table inet labhold {
    chain hold {
        type filter hook forward priority -20; policy accept;
        iifname "labcust" oifname "labwan" counter drop
        iifname "labwan" oifname "labcust" counter drop
    }
}
RULES
}
deny() {
    local status=0
    peer "$1" ping -n -c 1 -W 1 "$2" >/dev/null || status=$?
    [[ $status == 1 ]]
}
reset_queues() {
    local dev
    for dev in labwan labcust; do
        if tc qdisc show dev "$dev" | grep -q 'qdisc htb 1: root'; then
            tc qdisc del dev "$dev" root
        fi
    done
}
# Exercise only the rate-control portion of a mode switch. The shared
# bridge keeps its independently checked address bindings and source NAT.
nft -f - <<'RULES'
table inet mode_isolation {
    chain protect {
        type filter hook forward priority -25; policy accept;
        iifname "labcust" oifname { "personal", "management" } counter drop
    }
}
RULES
peer 5 nft -f - <<'RULES'
table inet mode_audit {
    chain incoming {
        type filter hook input priority -200; policy accept;
        ip saddr 198.51.100.2 ip daddr 192.0.2.55 icmp type echo-request counter
        ip saddr 198.51.100.2 ip daddr 192.0.2.2 icmp type echo-request counter
    }
}
RULES
mode_paths() {
    independent
    deny 5 192.0.3.2
    deny 6 2001:db8:4::2
    # Borrow neither an unassigned source nor a return path to that source.
    peer 5 ip addr add 192.0.2.55/32 dev station
    local rc=0
    peer 5 ping -n -I 192.0.2.55 -c 1 -W 1 198.51.100.2 >/dev/null || rc=$?
    [[ $rc == 1 ]]
    peer 2 ping -n -c 1 -W 2 192.0.2.2 >/dev/null
    deny 2 192.0.2.55
    peer 5 nft list chain inet mode_audit incoming >"$dir/mode-audit"
    grep -Eq 'daddr 192[.]0[.]2[.]2 .*counter packets [1-9]' "$dir/mode-audit"
    grep -Eq 'daddr 192[.]0[.]2[.]55 .*counter packets 0 bytes 0' "$dir/mode-audit"
    peer 5 ip addr del 192.0.2.55/32 dev station
}
sha256sum "$dir/shape.db" "$dir/batch" "$dir/classifier" >"$dir/mode-before"
# The unprivileged controller owns the SQLite transaction. The parent
# accepts only the next expected step and never executes received text.
mode_password=$(openssl rand -hex 24)
printf '%s' "$mode_password" | as_customer "$dir/portal_admin_init" "$dir/mode-state"
start_driver() {
    coproc DRIVER { exec setpriv --reuid="$SUDO_UID" --regid="$SUDO_GID" --clear-groups --no-new-privs "$dir/mode-driver" "$dir/mode-state" "$@"; }
    driver_pid=$DRIVER_PID
    printf '%s\n' "$mode_password" >&"${DRIVER[1]}"
}
start_driver
expect_step() {
    local step
    read -r -t 10 step <&"${DRIVER[0]}"
    [[ $step == "$1" ]]
}
complete_step() {
    printf '%s\n' "${1:-1}" >&"${DRIVER[1]}"
}
expect_step hold
hold_customers
complete_step
expect_step open
pause_portal() {
nft -f - <<'RULES'
table inet portal_pause {
    chain gate {
        type filter hook input priority -30; policy accept;
        iifname "labcust" tcp dport 8080 counter reject with tcp reset
    }
}
RULES
}
pause_portal
remove_rates() {
    local dev
    reset_queues
    for dev in labwan labcust; do
        [[ $(tc qdisc show dev "$dev") != *htb* ]]
    done
}
suspend_rates() {
    remove_rates
    nft delete table inet labhold
}
remove_rates
complete_step
expect_step release
nft delete table inet labhold
complete_step
portal_closed
mode_paths
flow open_up
flow open_down

# Stop halfway through restoring the two queue trees. A second root
# installation must fail. Neither direction may leak through the guard.
expect_step hold
hold_customers
complete_step
expect_step kahaf
awk '/^qdisc add dev labwan root/{wan=1} wan' "$dir/batch" >"$dir/partial-wan"
tc -batch "$dir/partial-wan"
if tc -batch "$dir/partial-wan" 2>"$dir/duplicate-root"; then exit 1; fi
grep -qi 'File exists\|Exclusivity flag' "$dir/duplicate-root"
tc qdisc show dev labwan | grep -q 'qdisc htb 1: root'
[[ $(tc qdisc show dev labcust) != *htb* ]]
deny 5 198.51.100.2
deny 2 2001:db8:1::3
portal_closed
independent
# Report the failed install. Roll back under the same guard before retry.
complete_step 0
expect_step open
remove_rates
complete_step
expect_step release
nft delete table inet labhold
complete_step
portal_closed
mode_paths
expect_step hold
hold_customers
complete_step
expect_step kahaf
reset_queues
tc -batch "$dir/batch"
for dev in labwan labcust; do
    tc qdisc show dev "$dev" | grep -q 'qdisc htb 1: root'
done
complete_step
expect_step release
nft -f - <<'RULES'
delete table inet portal_pause
delete table inet labhold
RULES
complete_step
expect_step hold
portal_active
echo "PASS authenticated SQLite mode rollback and retry with real namespace queues"
hold_customers
pause_portal
complete_step
expect_step kahaf
reset_queues
tc -batch "$dir/partial-wan"
kill -KILL "$driver_pid"
rc=0
wait "$driver_pid" || rc=$?
[[ $rc == 137 ]]
driver_pid=
deny 5 198.51.100.2
deny 2 2001:db8:1::3
portal_closed
independent

# Keep the validated classifier. A neighbor observation alone must never
# authorize a new station. Challenge the exact lab pairs after cache eviction.
confirm_pairs() {
    local i mac address family
    sha256sum --check "$dir/mode-before" || return 1
    for i in 2 3 4; do
        mac="02:ab:00:00:00:0$((i-1))"
        for address in "192.0.2.$i" "2001:db8:1::$i"; do
            family=-4
            if [[ $address == *:* ]]; then family=-6; fi
            ip "$family" neigh flush to "$address" dev labcust || return 1
            if ! ping "$family" -n -I labcust -c 2 -W 1 -i .1 "$address" >/dev/null; then
                missing=$address
                return 1
            fi
            ip "$family" neigh show to "$address" dev labcust |
                grep -Eiq "lladdr $mac (REACHABLE|DELAY|STALE|PROBE)" || return 1
        done
    done
}
peer 7 ip -6 addr del 2001:db8:1::4/64 dev station
start_driver recover
expect_step hold
nft list table inet labhold >/dev/null
complete_step
expect_step kahaf
missing=
if confirm_pairs; then exit 1; fi
[[ $missing == 2001:db8:1::4 ]]
complete_step 0
expect_step hold
deny 5 198.51.100.2
deny 2 2001:db8:1::3
portal_closed
independent
peer 7 ip -6 addr add 2001:db8:1::4/64 dev station nodad
peer 7 ip -6 route replace default via 2001:db8:1::1
complete_step
expect_step kahaf
confirm_pairs
reset_queues
tc -batch "$dir/batch"
for dev in labwan labcust; do
    tc qdisc show dev "$dev" | grep -q 'qdisc htb 1: root'
done
complete_step
expect_step release
nft -f - <<'RULES'
delete table inet portal_pause
delete table inet labhold
RULES
complete_step
wait "$driver_pid"
driver_pid=
echo "PASS interrupted controller, missing IPv6 held, refreshed pairs and guarded queue recovery"
portal_active
# A real private worker reopens revision 2. Only acknowledge the expected
# transitions. Never accept a command or path from the unprivileged worker.
coproc DRIVER { exec setpriv --reuid="$SUDO_UID" --regid="$SUDO_GID" --clear-groups --no-new-privs "$dir/mode-driver" "$dir/mode-state" serve "$dir/mode-run"; }
driver_pid=$DRIVER_PID
expect_step hold
hold_customers
pause_portal
complete_step
restore_customer_paths() {
    local dev
    expect_step kahaf
    confirm_pairs
    reset_queues
    tc -batch "$dir/batch"
    for dev in labwan labcust; do
        tc qdisc show dev "$dev" | grep -q 'qdisc htb 1: root'
    done
    complete_step
    expect_step release
    nft -f - <<'RULES'
delete table inet portal_pause
delete table inet labhold
RULES
    complete_step
}
restore_customer_paths
for _ in {1..100}; do
    [[ -S $dir/mode-run/control.sock ]] && break
    sleep .05
done
[[ -S $dir/mode-run/control.sock ]]
printf '%s' "$mode_password" | setpriv --reuid="$SUDO_UID" --regid="$SUDO_GID" --clear-groups --no-new-privs python3 -I tests/policy/mode_packets.py "$dir/controls" &
client_pid=$!
unset mode_password
expect_step hold
hold_customers
pause_portal
complete_step
expect_step open
remove_rates
complete_step
expect_step release
nft delete table inet labhold
complete_step
for _ in {1..100}; do
    [[ -f $dir/controls/opened ]] && break
    sleep .05
done
[[ -f $dir/controls/opened ]]
portal_closed
mode_paths
peer 5 ping -n -c 2 -W 1 -i .1 198.51.100.2 >/dev/null
peer 6 ping -n -c 2 -W 1 -i .1 2001:db8:2::2 >/dev/null
touch "$dir/controls/verified"
expect_step hold
hold_customers
complete_step
restore_customer_paths
wait "$client_pid"
client_pid=
kill -TERM "$driver_pid"
wait "$driver_pid"
driver_pid=
[[ ! -S $dir/mode-run/control.sock ]]
portal_active
echo "PASS authenticated HTTPS mode transitions with real guarded queues, dual-stack paths and portal"
stop_portal
nft delete table inet labportal
echo "PASS portal blocked during suspension and partial restore, same listener and isolated accounts restored"
mode_paths
flow kahaf_up
flow kahaf_down
sha256sum --check "$dir/mode-before"
peer 5 nft delete table inet mode_audit
nft delete table inet mode_isolation
echo "PASS shared mode rate suspension, guarded partial restore, exact policy inputs and dual-stack caps"
# Keep the same two translated flows open while one lease expires.
turnover=tests/policy/shape_turnover.py
peer 2 python3 "$turnover" "$dir" receive &
receiver=$!
for _ in {1..100}; do
    [[ -f $dir/turnover.ready ]] && break
    sleep .02
done
[[ -f $dir/turnover.ready ]]
peer 5 python3 "$turnover" "$dir" 2 &
survivor=$!
peer 7 python3 "$turnover" "$dir" 4 &
expiring=$!
# A non-root timer watches an actual DHCP deadline while traffic continues.
# A failed timer or invalid generation leaves forwarding held for teardown.
if ! as_customer timeout 12 "$dir/shape" "$dir/timed.db" --timer "$dir/timed" "$dir/timed-rules"; then
    hold_customers
    exit 1
fi
hold_customers
[[ -f $dir/turnover.before ]]
tc class show dev labwan | grep -q 'htb 1:2 '
cmp "$dir/timed" "$dir/expiry"
cmp "$dir/timed-rules" "$dir/survivors"
install_generation() {
    reset_queues
    tc -batch "$1"
    {
        echo "delete table inet labshape"
        cat "$2"
        echo "delete table inet labhold"
    } >"$dir/expire-commit"
    nft -c -f "$dir/expire-commit"
    nft -f "$dir/expire-commit"
}
install_generation "$dir/timed" "$dir/timed-rules"
touch "$dir/turnover.changed"
for dev in labwan labcust; do
    classes=$(tc class show dev "$dev")
    [[ $classes == *"htb 1:1 "* && $classes != *"htb 1:2 "* ]]
    filters=$(tc filter show dev "$dev" parent 1:)
    [[ $filters != *"192.0.2.4"* && $filters != *"2001:db8:1::4"* ]]
done
independent
for _ in {1..300}; do
    [[ -f $dir/turnover.expired ]] && break
    sleep .02
done
[[ -f $dir/turnover.expired ]]
deny 7 198.51.100.2
deny 7 2001:db8:2::2
deny 2 192.0.2.4
deny 2 2001:db8:1::4
echo "PASS DHCP expiry, active upload rate change and stale class removal"
hold_customers
# Reuse .4 on station 6 while station 7 keeps sending with that source.
# Withdraw the old IPv4 NAT mappings under the forwarding guard. Never
# flush unrelated customers. Accept dynamic ARP only from the new binding.
conntrack -L -f ipv4 -p udp -s 192.0.2.4 --sport 44554 >"$dir/old-flow"
grep -q 'sport=44554' "$dir/old-flow"
conntrack -D -f ipv4 -s 192.0.2.4
conntrack -L -f ipv4 -s 192.0.2.4 >"$dir/retired"
[[ ! -s $dir/retired ]]
nft -f - <<'RULES'
table arp lab_reuse {
    chain input {
        type filter hook input priority -10; policy accept;
        iifname "labcust" arp saddr ip 192.0.2.4 ether saddr != 02:ab:00:00:00:02 counter drop
        iifname "labcust" arp saddr ip 192.0.2.4 arp saddr ether != 02:ab:00:00:00:02 counter drop
    }
}
table inet lab_return {
    chain forward {
        type filter hook forward priority -15; policy accept;
        iifname "labwan" oifname "labcust" ip daddr 192.0.2.4 ct direction reply ct state established counter accept
        iifname "labwan" oifname "labcust" ip daddr 192.0.2.4 counter drop
    }
}
RULES
ip neigh flush to 192.0.2.4 dev labcust
peer 6 ip addr add 192.0.2.4/32 dev station
install_generation "$dir/reuse" "$dir/reassigned"
peer 6 python3 "$turnover" "$dir" 6 &
new_owner=$!
touch "$dir/turnover.reused"
wait "$receiver"
wait "$survivor"
wait "$expiring"
wait "$new_owner"
ip neigh show to 192.0.2.4 dev labcust | grep -Ei 'lladdr 02:ab:00:00:00:02 (REACHABLE|STALE|DELAY|PROBE)'
echo "PASS dynamic ARP, retired NAT mapping and isolated UDP download"
deny 6 198.51.100.2
deny 7 198.51.100.2
peer 6 ping -n -I 192.0.2.4 -c 2 -W 2 -i .1 198.51.100.2 >/dev/null
independent
hold_customers
peer 6 ip addr del 192.0.2.4/32 dev station
ip neigh flush to 192.0.2.4 dev labcust
nft delete table inet lab_return
nft delete table arp lab_reuse
echo "PASS active IP reuse, old MAC denial and shared new-owner cap"
# Dedicated download generation. Both old TCP endpoints remain open while
# we retire the same dual-stack address pair and move it between stations.
install_generation "$dir/prior" "$dir/classifier"
await_continuity() {
    for _ in {1..150}; do
        [[ -f $dir/survived$1 ]] && return
        sleep .03
    done
    return 1
}
peer 2 python3 tests/policy/shape_continuity.py "$dir" server &
continuity_server=$!
peer 5 python3 tests/policy/shape_continuity.py "$dir" client &
continuity_client=$!
await_continuity 0
download=tests/policy/shape_download.py
declare -a old_tcp=()
for family in 4 6; do
    peer 2 python3 "$download" "$dir" server old "$family" &
    old_tcp+=("$!")
    peer 7 python3 "$download" "$dir" client old "$family" &
    old_tcp+=("$!")
    for _ in {1..500}; do
        [[ -f $dir/old$family.received ]] && break
        sleep .025
    done
    [[ -f $dir/old$family.received ]]
done

# Prove both live sockets carry fresh data without queues before the
# guarded transfer. The next install must use the successor's rates.
hold_customers
suspend_rates
touch "$dir/unshaped"
for family in 4 6; do
    for _ in {1..200}; do
        [[ -f $dir/old$family.exchanged ]] && break
        sleep .025
    done
    [[ -f $dir/old$family.exchanged ]]
done
independent
hold_customers
# Check both directions of the original tuple, including flows initiated
# upstream. Scope deletions to the relinquished address, never the zone.
retire_address() {
    local af=$1 address=$2 direction file="$dir/ct-$1"
    if [[ ${3:-} == established ]]; then
        conntrack -L -f "$af" -p tcp -s "$address" --sport 45100 --dport 45200 >"$file"
        grep -q ESTABLISHED "$file"
    fi
    for direction in -s -d; do
        conntrack -L -f "$af" "$direction" "$address" >"$file"
        if [[ -s $file ]]; then
            conntrack -D -f "$af" "$direction" "$address"
        fi
        conntrack -L -f "$af" "$direction" "$address" >"$file"
        [[ ! -s $file ]]
    done
}
retire_address ipv4 192.0.2.4 established
retire_address ipv6 2001:db8:1::4 established
# The namespace owns both tables. Install the pair as one transaction.
nft -f "$dir/owner-new"
flush_pair() {
    ip neigh flush to 192.0.2.4 dev labcust
    ip -6 neigh flush to 2001:db8:1::4 dev labcust
}
learn_pair() {
    local mac=$1
    ping -n -I labcust -c 2 -W 2 -i .1 192.0.2.4 >/dev/null
    ping -6 -n -I labcust -c 2 -W 2 -i .1 2001:db8:1::4 >/dev/null
    ip neigh show to 192.0.2.4 dev labcust | grep -Ei "lladdr $mac (REACHABLE|STALE|DELAY|PROBE)"
    ip -6 neigh show to 2001:db8:1::4 dev labcust | grep -Ei "lladdr $mac (REACHABLE|STALE|DELAY|PROBE)"
}
flush_pair
# The previous station still answers, but the new station has no address
# yet. Neither ARP nor IPv6 discovery may fall back to the former owner.
for dst in 192.0.2.4 2001:db8:1::4; do
    status=0
    ping -n -I labcust -c 1 -W 1 "$dst" >/dev/null || status=$?
    [[ $status == 1 ]]
done
nft list chain arp lab_owner learn | grep -Eq 'counter packets [1-9]'
nft list chain ip6 lab_owner learn | grep -Eq 'counter packets [1-9]'
echo "PASS absent successor fails closed with both previous-owner replies observed"
peer 6 ip addr add 192.0.2.4/32 dev station
peer 6 ip -6 addr add 2001:db8:1::4/128 dev station nodad
# Deliberately delay the former station's real kernel replies. Check a
# fresh drop counter after the correct dynamic entries are established.
peer 7 tc qdisc add dev station root netem delay 350ms
drops6() {
    nft -j list chain ip6 lab_owner learn | python3 -c '
import json, sys
rules = [obj["rule"] for obj in json.load(sys.stdin)["nftables"] if "rule" in obj]
print(next(x["counter"]["packets"] for x in rules[0]["expr"] if "counter" in x))'
}
flush_pair
learn_pair 02:ab:00:00:00:02
sleep .6
before=$(drops6)
flush_pair
learn_pair 02:ab:00:00:00:02
sleep .6
[[ $(drops6) -gt $before ]]
learn_pair 02:ab:00:00:00:02
peer 7 tc qdisc del dev station root
echo "PASS dynamic ARP and NDP, cache eviction, delayed NA rejection and relearning"
nft -f - <<'RULES'
table inet lab_download {
    chain returns {
        type filter hook forward priority -15; policy accept;
        iifname "labwan" oifname "labcust" ip daddr 192.0.2.4 ct direction reply ct state established counter accept
        iifname "labwan" oifname "labcust" ip daddr 192.0.2.4 counter drop
        iifname "labwan" oifname "labcust" ip6 daddr 2001:db8:1::4 ct direction reply ct state established counter accept
        iifname "labwan" oifname "labcust" ip6 daddr 2001:db8:1::4 tcp sport 45200 counter drop
        iifname "labwan" oifname "labcust" ip6 daddr 2001:db8:1::4 counter drop
    }
}
RULES
# Observe wrong-owner packets before socket lookup. A closed port or a
# TCP sequence mismatch must not hide a leak to the replacement device.
peer 6 nft -f - <<'RULES'
table inet audit_old {
    chain incoming {
        type filter hook input priority -200; policy accept;
        tcp sport 45200 counter
    }
}
RULES
peer 7 nft -f - <<'RULES'
table inet audit_new {
    chain incoming {
        type filter hook input priority -200; policy accept;
        tcp sport 45201 counter
    }
}
RULES
install_generation "$dir/reuse" "$dir/reassigned"
tc filter show dev labcust parent 1: >"$dir/download-filters"
grep -q '192.0.2.4' "$dir/download-filters"
grep -q '2001:db8:1::4' "$dir/download-filters"
! grep -q 'classid 1:2' "$dir/download-filters" || exit 1
touch "$dir/moved"
for family in 4 6; do
    peer 2 python3 "$download" "$dir" server new "$family" &
    sender=$!
    peer 6 python3 "$download" "$dir" client new "$family"
    wait "$sender"
done
for pid in "${old_tcp[@]}"; do wait "$pid"; done
nft list chain inet lab_download returns >"$dir/return-stats"
grep -Eq 'tcp sport 45200 counter packets [1-9]' "$dir/return-stats"
peer 6 nft list chain inet audit_old incoming | grep -q 'counter packets 0 bytes 0'
peer 7 nft list chain inet audit_new incoming | grep -q 'counter packets 0 bytes 0'
learn_pair 02:ab:00:00:00:02
deny 7 198.51.100.2
deny 7 2001:db8:2::2
independent
echo "PASS shared TCP payloads across suspension and capped successor after ownership change"
echo "PASS established TCP downloads retired on both endpoints, dual-stack caps and no cross-owner packets"
echo "PASS IPv6 reassignment, scoped conntrack retirement and stale return rejection"
# Repeat with both original ports immediately after endpoint retirement.
# The original negative counters above must pass before the tuple is reused.
peer 6 nft delete table inet audit_old
peer 7 nft add rule inet audit_new incoming tcp sport 45200 counter
for family in 4 6; do
    peer 2 python3 "$download" "$dir" server reuse "$family" &
    sender=$!
    peer 6 python3 "$download" "$dir" client reuse "$family"
    wait "$sender"
done
peer 7 nft list chain inet audit_new incoming | grep -Eq 'tcp sport 45200 counter packets 0 bytes 0'
echo "PASS same IPv4 NAT and IPv6 TCP tuple reuse, fresh payloads and former-owner isolation"
touch "$dir/continue1"
await_continuity 1
hold_customers
peer 7 nft delete table inet audit_new
retire_address ipv4 192.0.2.4
retire_address ipv6 2001:db8:1::4
# A failed second operation must not publish the first deletion.
if nft -f - <<'RULES'
delete table arp lab_owner
delete table ip6 nonexistent_lab_generation
RULES
then
    exit 1
fi
nft list chain arp lab_owner learn | grep -qi '02:ab:00:00:00:02'
nft list chain ip6 lab_owner learn | grep -qi '02:ab:00:00:00:02'
deny 5 198.51.100.2
independent
echo "PASS failed neighbor policy transaction retained the current pair and forwarding hold"
{
    echo 'delete table arp lab_owner'
    echo 'delete table ip6 lab_owner'
    cat "$dir/owner-old"
} | nft -f -
flush_pair
learn_pair 02:ab:00:00:00:03
nft delete table inet lab_download
install_generation "$dir/prior" "$dir/classifier"
peer 7 ping -n -c 2 -W 2 -i .1 198.51.100.2 >/dev/null
peer 7 ping -n -c 2 -W 2 -i .1 2001:db8:2::2 >/dev/null
for pair in "192.0.2.4 198.51.100.2" "2001:db8:1::4 2001:db8:2::2"; do
    status=0
    peer 6 ping -n -I "${pair% *}" -c 1 -W 1 "${pair#* }" >/dev/null || status=$?
    [[ $status == 1 ]]
done
touch "$dir/continue2"
await_continuity 2
independent
echo "PASS reverse ownership, original dual-stack access restored and successor denied"
hold_customers
peer 6 ip addr del 192.0.2.4/32 dev station
peer 6 ip -6 addr del 2001:db8:1::4/128 dev station
flush_pair
nft delete table arp lab_owner
nft delete table ip6 lab_owner
# Keep the previous generation in place until its guarded replacement.
install_generation "$dir/prior" "$dir/classifier"
peer 7 ping -n -c 2 -W 2 -i .1 2001:db8:2::2 >/dev/null
peer 2 ping -n -c 2 -W 2 -i .1 2001:db8:1::4 >/dev/null
conntrack -L -f ipv6 -s 2001:db8:1::4 >"$dir/before6"
[[ -s $dir/before6 ]]
# Guard only the affected address through timer processing. The ordinary
# short customer hold still protects each non-atomic queue replacement.
nft -f - <<'RULES'
table inet expiry6 {
 chain hold {
  type filter hook forward priority -21; policy accept;
  iifname "labcust" ip6 saddr 2001:db8:1::4 drop
  oifname "labcust" ip6 daddr 2001:db8:1::4 drop
 }
}
RULES
as_customer timeout 32 "$dir/shape" "$dir/clock6.db" --timer6 "$dir" &
producer6=$!
for _ in {1..450}; do
    [[ -f $dir/withdrawn6 ]] && break
    kill -0 "$producer6"
    sleep .025
done
[[ -f $dir/withdrawn6 ]]
cmp "$dir/expired6" "$dir/conflict6"
cmp "$dir/denied6" "$dir/blocked6"
# A new process starts with zero IPv6 grants. Separately revalidate the
# two unaffected stations before releasing the existing scoped guard.
if grep -Eq 'protocol ipv6|ip6 [sd]addr' "$dir/restart6" "$dir/restart-rules6"; then exit 1; fi
grep -q '192.0.2.4' "$dir/restart6"
cmp "$dir/expired6" "$dir/other6"
cmp "$dir/denied6" "$dir/other-rules6"
hold_customers
retire_address ipv6 2001:db8:1::4
install_generation "$dir/other6" "$dir/other-rules6"
nft delete table inet expiry6
for dev in labwan labcust; do
    filters=$(tc filter show dev "$dev" parent 1:)
    [[ $filters == *"192.0.2.4"* && $filters != *"2001:db8:1::4"* ]]
done
deny 7 2001:db8:2::2
deny 2 2001:db8:1::4
peer 6 ping -n -c 2 -W 2 -i .1 2001:db8:2::2 >/dev/null
independent
touch "$dir/continue3"
await_continuity 3
peer 2 python3 "$download" "$dir" server v4only 4 &
sender=$!
peer 7 python3 "$download" "$dir" client v4only 4
wait "$sender"
echo "PASS independent IPv6 withdrawal in both directions, IPv4 remains capped"
# Removing HTB must never resurrect withdrawn IPv6 evidence.
hold_customers
suspend_rates
deny 7 2001:db8:2::2
deny 2 2001:db8:1::4
peer 7 ping -n -c 1 -W 2 198.51.100.2 >/dev/null
peer 6 ping -n -c 1 -W 2 2001:db8:2::2 >/dev/null
independent
echo "PASS expired IPv6 remains isolated without HTB before fresh confirmation"
touch "$dir/renew6"
wait "$producer6"
cmp "$dir/recovered6" "$dir/prior"
cmp "$dir/approved6" "$dir/classifier"
hold_customers
retire_address ipv6 2001:db8:1::4
install_generation "$dir/recovered6" "$dir/approved6"
peer 2 ping -n -c 2 -W 2 -i .1 2001:db8:1::4 >/dev/null
peer 2 python3 "$download" "$dir" server renew6 6 &
sender=$!
peer 7 python3 "$download" "$dir" client renew6 6
wait "$sender"
touch "$dir/continue4"
wait "$continuity_client"
wait "$continuity_server"
independent
echo "PASS fresh confirmed IPv6 recovery and restored cap"
hold_customers
# Stop after the first queue has been installed, then start from the
# observed partial state. Never republish the obsolete generation.
reset_queues
head -n 1 "$dir/refreshed" >"$dir/partial"
tc -batch "$dir/partial"
deny 5 198.51.100.2
deny 2 2001:db8:1::3
independent
reset_queues
tc -batch "$dir/refreshed"
{
    echo "delete table inet labshape"
    cat "$dir/replacement"
    echo "delete table inet labhold"
} >"$dir/commit"
nft -c -f "$dir/commit"
nft -f "$dir/commit"
# Station 6's old MAC and station 7's detached binding cannot upload.
deny 6 198.51.100.2
deny 7 198.51.100.2
deny 7 2001:db8:2::2
deny 2 192.0.2.4
deny 2 2001:db8:1::4
peer 6 ip link set station address 02:ab:00:00:00:12
ip neigh flush dev labcust
ip -6 neigh flush dev labcust
peer 6 ping -n -c 2 -W 2 -i .1 2001:db8:2::2 >/dev/null
flow refreshed
flow renewed
independent
echo "PASS interrupted queue update, stale MAC denial, detached owner denial and renewed caps"
nft delete table inet labshape
echo "PASS pre-NAT classification, translated source, unknown address denial and recovery"
for order in high low; do
    tc qdisc del dev labwan root
    tc qdisc del dev labcust root
    tc -batch "$dir/$order"
    flow "$order"
done
tc qdisc del dev labwan root
tc qdisc del dev labcust root
flow restored
independent
echo "PASS shared rates across stations, reversed priorities, independent paths and removal"
