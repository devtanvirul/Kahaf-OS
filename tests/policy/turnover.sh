# Only PID 1 in the isolated VM. Replace both directions in one nft transaction.
cd /
link=$(cat /sys/class/net/eth0/ifindex)
for stage in fresh conflict rotated short; do
    echo "POLICY_READY inventory_$stage"
    : >/tmp/rows
    while read -r row; do
        [ "$row" != end ] || break
        echo "$row" >>/tmp/rows
    done
    [ "$row" = end ] || exit 1
    eligible
    echo 'flush set inet kahaf_shared send6' >/tmp/rules
    echo 'flush set inet kahaf_shared recv6' >>/tmp/rules
    if /grant6 "$link" </tmp/rows >/tmp/grants; then
        cat /tmp/grants >>/tmp/rules
    else
        nft -f /tmp/rules
        exit 1
    fi
    cat /tmp/rules
    nft -f /tmp/rules
    if [ "$stage" = rotated ]; then
        fw4 reload
        check_fw
    fi
    sync_host "v6_$stage"
done
sleep 9
sync_host v6_elapsed
nft list table inet kahaf_shared
echo SHARED_IPV6_PASS
echo POLICY_READY done
reboot -f
exit 0
