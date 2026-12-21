# Disposable guest only. The lab has exclusive use of the connection mark.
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
add rule inet kahaf_shared gate $outbound ct state new ct mark 0 ct mark set $3
add rule inet kahaf_shared gate $outbound ct state { new, established } ct mark $3 accept
add rule inet kahaf_shared gate $inbound ct state established ct mark $3 accept
RULES
    done
}

publish_owners() {
    eligible
    echo 'flush chain inet kahaf_shared gate' >/tmp/policy
    case "$1" in
        first)
            owner_rules 3 3 101 >>/tmp/policy
            owner_rules 6 6 102 >>/tmp/policy ;;
        gap) ;;
        second)
            owner_rules 3 13 103 >>/tmp/policy
            owner_rules 6 3 104 >>/tmp/policy
            for family in ipv4 ipv6; do
                for protocol in tcp udp; do
                    echo "add rule inet kahaf_shared gate iifname eth2 oifname eth0 meta nfproto $family meta l4proto $protocol ct direction reply ct mark 101 counter drop" >>/tmp/policy
                done
            done ;;
        *) exit 1 ;;
    esac
    echo 'add rule inet kahaf_shared gate iifname eth0 counter drop' >>/tmp/policy
    echo 'add rule inet kahaf_shared gate oifname eth0 counter drop' >>/tmp/policy
    nft -f /tmp/policy
}
publish_owners first
sync_host owner_first
publish_owners gap
sync_host owner_gap
publish_owners second
fw4 reload
check_fw
sync_host owner_second
nft list chain inet kahaf_shared gate >/tmp/owner_result
cat /tmp/owner_result
# Both protocols and both IP families must see real old-mark reply drops.
[ "$(grep -Ec 'ct mark .*counter packets [1-9][0-9]* bytes [0-9]+ drop' /tmp/owner_result)" = 4 ]
echo HANDOVER_PASS
echo POLICY_READY done
reboot -f
exit 0
