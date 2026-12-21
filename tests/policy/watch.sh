# PID 1 in the isolated guest only. Each dnsmasq launch has a new lease file.
watch_pid() {
    ubus call service list '{"name":"kahaf-watch"}' | jsonfilter -e '@["kahaf-watch"].instances.lab.pid'
}
stop_dns() {
    old=$(cat /tmp/lab-dns.pid)
    [ "$old" -gt 1 ] && [ "$(cat /proc/$old/comm)" = dnsmasq ] || exit 1
    kill "$old"
    sleep 2
    [ ! -e /proc/$old ] || exit 1
}
start_generation() {
    [ ! -e "$dir/leases.$1" ] || exit 1
    : >"$dir/leases.$1"
    chmod 600 "$dir/leases.$1"
    start_dns "$dir/leases.$1"
    dns_pid=$(cat /tmp/lab-dns.pid)
    started=$(awk '{print $22}' "/proc/$dns_pid/stat")
    echo "$1 $dns_pid $started $boot" >"$dir/new"
    mv "$dir/new" "$dir/active"
}
boot=$(cat /proc/sys/kernel/random/boot_id)
dir=/tmp/lease-lab
mkdir -m 700 "$dir"
if [ "$cold" = 1 ]; then
    . /cold.sh
    exit 1
fi
stop_dns
start_generation 1
apply_leases /dev/null
ubus call service set '{"name":"kahaf-watch","instances":{"lab":{"command":["/lease-watch"],"respawn":["3600","12","3"]}}}'
sleep 2
ubus call service list '{"name":"kahaf-watch"}' >/tmp/watch-status
cat /tmp/watch-status
[ "$(jsonfilter -i /tmp/watch-status -e '@["kahaf-watch"].instances.lab.respawn.timeout')" = 12 ] || exit 1
first=$(watch_pid)
[ "$first" -gt 1 ] || exit 1
sync_host watch_acquire
[ "$(wc -l <"$dir/leases.1")" -eq 3 ]
sync_host clock_wait
# Only PID 1 in the private VM calls this. The host peer independently checks
# the offset before acknowledging a successful one-shot synchronization.
date -s "@$(( $(date +%s) - 30 ))"
echo "GUEST_BEFORE $(date +%s)"
ntpd -n -q -p 10.90.9.2
echo "GUEST_AFTER $(date +%s)"
sync_host ntp_verified
touch "$dir/synchronized"
sleep 3
sync_host watch_ready
# Do not call apply_leases anywhere below. Only the consumer updates nft.
[ "$(watch_pid)" = "$first" ] && [ "$(cat /proc/$first/comm)" = lease-watch ] || exit 1
kill -9 "$first"
sleep 5
[ -z "$(watch_pid)" ] || exit 1
sync_host watch_lost
[ -z "$(watch_pid)" ] || exit 1
sleep 9
second=$(watch_pid)
[ "$second" -gt 1 ] && [ "$first" != "$second" ] || exit 1
echo "WATCH_RESPAWN $first $second"
sync_host watch_recovered
# Same live PID, incompatible start tick. Retire this generation even
# when the previous record is restored. Only a new generation can recover.
cp "$dir/active" "$dir/saved"
echo "1 $dns_pid $((started+1)) $boot" >"$dir/new"
mv "$dir/new" "$dir/active"
sleep 2
sync_host wrong_identity
mv "$dir/saved" "$dir/active"
sleep 2
sync_host retired_identity
stop_dns
sync_host producer_down
start_generation 2
# The first generation still has three unexpired records. A delayed write
# to it must never grant access to a peer in generation two.
touch "$dir/leases.1"
sleep 2
sync_host old_ignored
sync_host watch_acquire_again
sleep 3
sync_host producer_recovered
rm "$dir/synchronized"
sleep 2
sync_host clock_lost
touch "$dir/synchronized"
sleep 2
sync_host clock_recovered
[ "$(watch_pid)" = "$second" ] || exit 1
echo WATCH_RESYNC_PASS
echo "RETAIN_BOOT $boot"
awk '{print "RETAIN_LEASE " $0}' "$dir/leases.2"
