# Sourced only after the isolated shared guest has passed its existing tests.
# Use an independent DHCPv4-only pool, without starting a resolver.
start_dns() {
dnsmasq --conf-file=/dev/null --port=0 --bind-interfaces --interface=eth0 \
    --no-ping --dhcp-authoritative --dhcp-range=10.90.3.20,10.90.3.40,10m \
    --dhcp-host=02:00:00:00:00:03,10.90.3.23 \
    --dhcp-host=02:00:00:00:00:04,10.90.3.24 \
    --dhcp-host=02:00:00:00:00:06,10.90.3.26 \
    --dhcp-leasefile="$1" --pid-file=/tmp/lab-dns.pid --log-facility=/tmp/dhcp.log

}
[ "$cold" = 0 ] || return 0
start_dns /tmp/leases

apply_leases() {
    eligible
    printf 'flush set inet kahaf_shared send4\nflush set inet kahaf_shared recv4\n' >/tmp/v4
    if /lease-emit <"$1" >/tmp/validated; then
        while read -r mac addr ttl; do
            if grep -Eq "^renewed $mac (allow|grace)$" /decisions; then
                echo "add element inet kahaf_shared send4 { $mac . $addr timeout ${ttl}s }" >>/tmp/v4
                echo "add element inet kahaf_shared recv4 { $addr timeout ${ttl}s }" >>/tmp/v4
            fi
        done </tmp/validated
    else
        echo 'Lease snapshot invalid, clearing DHCPv4 grants'
    fi
    nft -f /tmp/v4
}
apply_leases /dev/null
sync_host dhcp
cat /tmp/leases
[ "$(wc -l </tmp/leases)" -eq 3 ]
apply_leases /tmp/leases
[ "$(wc -l </tmp/validated)" -eq 3 ]
sync_host bound
# These anomalies are injected only in copies, never into dnsmasq's database.
for kind in duplicate_ip duplicate_mac; do
    cp /tmp/leases /tmp/candidate
    case "$kind" in
        duplicate_ip) pair='02:00:00:00:00:09 10.90.3.23' ;;
        duplicate_mac) pair='02:00:00:00:00:03 10.90.3.39' ;;
    esac
    echo "$(( $(date +%s) + 120 )) $pair * *" >>/tmp/candidate
    apply_leases /tmp/candidate
    [ "$(wc -l </tmp/validated)" -eq 2 ]
    sync_host "$kind"
    apply_leases /tmp/leases
    sync_host "restored_$kind"
done
# Shorten only the renewed customer's lease in a test copy. Do not refresh
# the rules between the positive control and the expiry probe.
awk -v end="$(( $(date +%s) + 6 ))" '$3 == "10.90.3.23" { $1=end } { print }' /tmp/leases >/tmp/candidate
apply_leases /tmp/candidate
sync_host short_lease
sleep 7
sync_host timed_out
echo 'incomplete' >/tmp/candidate
apply_leases /tmp/candidate
sync_host malformed
apply_leases /tmp/leases
sync_host reconnect
apply_leases /tmp/leases
sync_host dhcp_pass
