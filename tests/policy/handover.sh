# Disposable guest only. Reserve low 16 bits, preserve an independent upper mark.
# Allocate a different nonzero generation for each grant, even on IP reuse.
owner_rules() {
    mac=02:00:00:00:00:0$1
    grep -Eq "^renewed $mac (allow|grace)$" /decisions || exit 1
    for family in ip ip6; do
        addr=10.90.3.$2
        if [ "$family" = ip6 ]; then addr=fd90:3::$2; fi
        outbound="iifname eth0 oifname eth2 ether saddr $mac $family saddr $addr ct direction original"
        inbound="iifname eth2 oifname eth0 $family daddr $addr ct direction reply"
        cat <<RULES
add rule inet kahaf_shared gate $outbound ct state new ct mark & 0xffff == 0 ct mark set ct mark | $3
add rule inet kahaf_shared gate $outbound ct state { new, established } ct mark & 0xffff == $3 counter name up$1 accept
add rule inet kahaf_shared gate $inbound ct state established ct mark & 0xffff == $3 counter name down$1 accept
RULES
    done
}

publish_owners() {
    [ "$(uci get firewall.lab.flow_offloading)" = 0 ] && [ "$(uci get firewall.lab.flow_offloading_hw)" = 0 ] || exit 1
    echo 'flush chain inet kahaf_shared gate' >/tmp/policy
    # A fresh, unconfirmed flow must not arrive with the reserved bits set,
    # even if another writer happened to choose the current grant number.
    echo 'add rule inet kahaf_shared gate iifname eth0 ct state new ct status & 0x8 == 0 ct mark & 0xffff != 0 counter drop' >>/tmp/policy
    case "$1" in
        first)
            owner_rules 3 3 "$left" >>/tmp/policy
            owner_rules 6 6 "$right" >>/tmp/policy ;;
        gap) ;;
        second)
            owner_rules 3 13 "$left" >>/tmp/policy
            owner_rules 6 3 "$right" >>/tmp/policy
            for family in ipv4 ipv6; do
                for protocol in tcp udp; do
                    echo "add rule inet kahaf_shared gate iifname eth2 oifname eth0 meta nfproto $family meta l4proto $protocol ct direction reply ct mark & 0xffff == $oldmark counter drop" >>/tmp/policy
                done
            done ;;
        *) exit 1 ;;
    esac
    echo 'add rule inet kahaf_shared gate iifname eth0 counter drop' >>/tmp/policy
    echo 'add rule inet kahaf_shared gate oifname eth0 counter drop' >>/tmp/policy
    nft -f /tmp/policy
}
if [ "${1:-}" = worker ]; then
    set -e
    cd /tmp/grants
    publish_owners gap
    /ids reserve >"pair.$$"
    read -r left right <"pair.$$"
    echo "$$ $left $right" >starting
    mv starting current
    # A request is scoped to this reservation, not just a reusable PID.
    while [ ! -f "request.$left" ]; do sleep 1; done
    read -r stage oldmark <"request.$left"
    case "$stage" in first|second) ;; *) exit 1 ;; esac
    publish_owners "$stage"
    while :; do
        nft -f - <<'RULES'
flush set inet kahaf_shared running
add element inet kahaf_shared running { "eth0" timeout 4s }
RULES
        touch "ready.$left"
        sleep 1
    done
fi

grant_pid() {
    ubus call service list '{"name":"kahaf-grants"}' | jsonfilter -e '@["kahaf-grants"].instances.lab.pid'
}
await_file() {
    tries=0
    while [ "$tries" -lt 25 ]; do
        tries=$((tries+1))
        if [ -f "$1" ]; then return 0; fi
        sleep 1
    done
    exit 1
}
mkdir -m 700 /tmp/grants
cd /tmp/grants
/ids init
# Independent test policy tags customer traffic before the gate. Require the
# same high bits after the gate for both original and reply directions.
nft -f - <<'RULES'
add counter inet kahaf_shared up3
add counter inet kahaf_shared down3
add counter inet kahaf_shared up6
add counter inet kahaf_shared down6
add set inet kahaf_shared running { type ifname; flags timeout; }
add chain inet kahaf_shared health { type filter hook forward priority -30; policy accept; }
add rule inet kahaf_shared health iifname @running accept
add rule inet kahaf_shared health oifname @running accept
add rule inet kahaf_shared health iifname eth0 counter drop
add rule inet kahaf_shared health oifname eth0 counter drop
add chain inet kahaf_shared external { type filter hook forward priority -20; policy accept; }
add rule inet kahaf_shared external iifname eth0 ct state new ct mark set ct mark | 0xabcd0000
add chain inet kahaf_shared verify { type filter hook forward priority -5; policy accept; }
add rule inet kahaf_shared verify iifname eth0 ct mark & 0xffff0000 == 0xabcd0000 counter accept
add rule inet kahaf_shared verify oifname eth0 ct mark & 0xffff0000 == 0xabcd0000 counter accept
add rule inet kahaf_shared verify iifname eth0 counter drop
add rule inet kahaf_shared verify oifname eth0 counter drop
RULES
# Both UDP timers are shortened only in this VM, before the first packet.
for timer in nf_conntrack_udp_timeout nf_conntrack_udp_timeout_stream; do
    echo 35 >"/proc/sys/net/netfilter/$timer"
    [ "$(cat "/proc/sys/net/netfilter/$timer")" = 35 ]
done
ubus call service set '{"name":"kahaf-grants","instances":{"lab":{"command":["/bin/sh","/handover.sh","worker"],"respawn":["3600","10","3"],"stderr":true}}}'
await_file current
read -r first oldmark oldright <current
[ "$first" -gt 1 ] && [ "$first" = "$(grant_pid)" ] || exit 1
echo "first 0" >pending
mv pending "request.$oldmark"
await_file "ready.$oldmark"
# Station keys 3 and 6 map to registered devices 2 and 5.
read_bytes() {
    nft list counter inet kahaf_shared "$1" | awk '/packets [0-9]+ bytes [0-9]+/ {print $4}'
}
snapshot_usage() {
    # Station keys are kept separate from the independent delta oracle.
    for key in 3 6; do
        up=$(read_bytes "up$key")
        down=$(read_bytes "down$key")
        [ -n "$up" ] && [ -n "$down" ] || exit 1
        echo "RAW_METER $key $up $down"
        echo "$((key-1)) $up $down" >>samples
    done
}
: >samples
snapshot_usage
nft add rule inet kahaf_shared external iifname eth0 ether saddr 02:00:00:00:00:03 ct state new ct mark set ct mark '|' "$oldmark"
sync_host mark_conflict
nft list chain inet kahaf_shared gate >conflicts
grep -E 'ct status .*counter packets [1-9][0-9]* bytes [0-9]+ drop' conflicts
nft -f - <<'RULES'
flush chain inet kahaf_shared external
add rule inet kahaf_shared external iifname eth0 ct state new ct mark set ct mark | 0xabcd0000
RULES
sync_host measure
snapshot_usage
/usage verify <samples
sync_host owner_first
rm current
kill -9 "$first"
sleep 5
[ -z "$(grant_pid)" ] || exit 1
sync_host owner_lost
await_file current
read -r second nextmark nextright <current
[ "$second" = "$(grant_pid)" ] && [ "$second" != "$first" ] && [ "$nextmark" -gt "$oldright" ] || exit 1
echo "GRANT_RESTART $first $oldmark $oldright -> $second $nextmark $nextright"
# The old request is still present. No new grant may exist yet.
[ -f "request.$oldmark" ] && [ ! -f "ready.$nextmark" ] || exit 1
sync_host owner_gap
echo "second $oldmark" >pending
mv pending "request.$nextmark"
await_file "ready.$nextmark"
fw4 reload
check_fw
sync_host owner_second
nft list chain inet kahaf_shared gate >/tmp/owner_result
cat /tmp/owner_result
[ "$(grep -Ec 'ct direction reply ct mark .*counter packets [1-9][0-9]* bytes [0-9]+ drop' /tmp/owner_result)" = 4 ]
echo HANDOVER_PASS
sleep 38
sync_host udp_idle
[ "$(grant_pid)" = "$second" ] || exit 1
nft list chain inet kahaf_shared verify >/tmp/verify
cat /tmp/verify
[ "$(grep -Ec 'counter packets [1-9][0-9]* bytes [0-9]+ accept' /tmp/verify)" = 2 ]
[ "$(grep -c 'counter packets 0 bytes 0 drop' /tmp/verify)" = 2 ]
echo MARK_RESTART_PASS
echo POLICY_READY done
reboot -f
exit 0
