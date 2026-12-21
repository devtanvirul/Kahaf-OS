# Sourced only by the opt-in PID 1 guest. All three customers enter eth0.
# These addresses model a trusted lease source, not discovery from traffic.
nft -f - <<'RULES'
table inet kahaf_shared {
    set send4 { type ether_addr . ipv4_addr; flags timeout; }
    set send6 { type ether_addr . ipv6_addr; flags timeout; }
    set recv4 { type ipv4_addr; flags timeout; }
    set recv6 { type ipv6_addr; flags timeout; }
    chain gate {
        type filter hook forward priority -10; policy accept;
        iifname "eth0" oifname "eth2" ether saddr . ip saddr @send4 accept
        iifname "eth0" oifname "eth2" ether saddr . ip6 saddr @send6 accept
        iifname "eth0" counter drop
        iifname "eth2" oifname "eth0" ip daddr @recv4 ct state established accept
        iifname "eth2" oifname "eth0" ip6 daddr @recv6 ct state established accept
        oifname "eth0" counter drop
    }
}
RULES

[ "$cold" = 0 ] || return 0

shared_update() {
    eligible
    for key in send4 send6 recv4 recv6; do
        echo "flush set inet kahaf_shared $key"
    done >/tmp/shared
    count=0
    while read -r stage mac access; do
        [ "$stage" = "$1" ] || continue
        case "$mac" in
            02:00:00:00:00:03) addr=$2 ;;
            02:00:00:00:00:04) addr=$3 ;;
            02:00:00:00:00:06) addr=6 ;;
            *) continue ;;
        esac
        count=$((count+1))
        [ "$addr" != absent ] || continue
        case "$access" in
            deny|notice) continue ;;
            allow|grace) ;;
            *) exit 1 ;;
        esac
        cat >>/tmp/shared <<SET
add element inet kahaf_shared send4 { $mac . 10.90.3.$addr }
add element inet kahaf_shared send6 { $mac . fd90:3::$addr }
add element inet kahaf_shared recv4 { 10.90.3.$addr }
add element inet kahaf_shared recv6 { fd90:3::$addr }
SET
    done </decisions
    [ "$count" = 3 ]
    nft -f /tmp/shared
}

shared_update initial 3 4
sync_host initial
shared_update cutoff 3 4
sync_host cutoff
shared_update renewed 3 4
sync_host renewed
# Withdraw the old addresses before releasing them to a new owner.
shared_update renewed absent absent
sync_host withdrawn
shared_update renewed 13 3
fw4 reload
check_fw
sync_host reassigned
nft list table inet kahaf_shared >/tmp/result
cat /tmp/result
[ "$(grep -Ec 'counter packets [1-9][0-9]* bytes [0-9]+ drop' /tmp/result)" = 2 ]
sync_host shared_pass
