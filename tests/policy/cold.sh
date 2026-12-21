# Fresh PID 1, no inherited network namespaces or nftables state.
previous=$(cat /previous)
[ "${#previous}" = 36 ] && [ "$previous" != "$boot" ] || exit 1
/lease-emit </stale >/tmp/replay
[ "$(wc -l </tmp/replay)" = 3 ] || exit 1
echo "BOOT_CHANGED $previous $boot"
# Simulate PID and start-tick reuse with a live producer. Its own file
# remains empty. Only the boot identifier distinguishes the replay.
start_generation 1
cp /stale "$dir/leases.2"
chmod 600 "$dir/leases.2"
touch "$dir/synchronized"
for identity in "$previous" "$boot"; do
    echo "2 $dns_pid $started $identity" >"$dir/new"
    mv "$dir/new" "$dir/active"
    if [ "$identity" = "$previous" ]; then
        /lease-watch &
        reader=$!
        stage=boot_replay
    else
        stage=boot_retired
    fi
    sleep 3
    kill -0 "$reader"
    sync_host "$stage"
done
stop_dns
start_generation 3
sleep 2
sync_host boot_empty
sleep 3
[ "$(wc -l <"$dir/leases.3")" = 3 ] || exit 1
kill -0 "$reader"
sync_host boot_bound
# Enable RA processing only on the isolated upstream after forwarding tests.
echo 2 >/proc/sys/net/ipv6/conf/eth2/accept_ra
echo 1 >/proc/sys/net/ipv6/conf/eth2/autoconf
sync_host upstream_ra
sleep 4
cat /proc/net/if_inet6
grep -Eq '^fd91000900000000505400fffe000009 .*eth2$' /proc/net/if_inet6
sync_host upstream_slaac
echo COLD_BOOT_PASS
echo POLICY_READY done
reboot -f
exit 0
