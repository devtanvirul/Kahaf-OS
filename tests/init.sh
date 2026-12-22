#!/bin/sh
# Shell contract test with captured procd calls. Does not launch an init system.
set -eu
dir=${1:?package files directory}
grep -q "option enabled '0'" "$dir/kahaf.config"
grep -q "option billing '0'" "$dir/kahaf.config"
sh -n "$dir/kahaf.init"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
sed "s|/etc/kahaf/state|$tmp/state|g;s|/var/run/kahaf-admin|$tmp/run|g" "$dir/kahaf.init" > "$tmp/init"
config_load() { test "$1" = kahaf; }
config_get_bool() {
    case "$*" in
        'enabled main enabled 0') enabled=$flag ;;
        'billing main billing 0') billing=$writer ;;
        *) return 1 ;;
    esac
}
writer=0
procd_open_instance() { echo open; }
procd_set_param() { echo "$*"; }
procd_close_instance() { echo close; }
procd_add_reload_trigger() { echo "$*"; }
. "$tmp/init"
test "$USE_PROCD" = 1
flag=0
test -z "$(start_service)"
flag=1
if start_service; then exit 1; fi
mkdir -m 700 "$tmp/state" "$tmp/run"
touch "$tmp/state/billing.db" "$tmp/state/admin.verifier"
start_service > "$tmp/calls"
grep -Fx "command /usr/libexec/kahaf/admin service $tmp/state $tmp/run" "$tmp/calls"
grep -Fx 'user kahaf' "$tmp/calls"
grep -Fx 'group kahaf' "$tmp/calls"
grep -Fx 'respawn 3600 5 3' "$tmp/calls"
writer=1
start_service > "$tmp/calls"
grep -Fx "command /usr/libexec/kahaf/billing service $tmp/state $tmp/run" "$tmp/calls"
test "$(grep -c '^command ' "$tmp/calls")" = 1
grep -Fx 'user kahaf' "$tmp/calls"
flag=0
test -z "$(start_service)"
flag=1
test "$(service_triggers)" = kahaf
test "$(tail -1 "$tmp/calls")" = close
echo 'PASS init contract, opt-in gate, missing state, identity and bounded respawn'

# Separate HTTPS daemon requires both gates, explicit L3 roles and key material.
grep -q "option https '0'" "$dir/kahaf.config"
sh -n "$dir/kahaf-https.init"
sed "s|/etc/kahaf/tls|$tmp/tls|g" "$dir/kahaf-https.init" >"$tmp/tls-init"
config_get_bool() {
    case "$1" in
        enabled) enabled=$flag ;;
        https) https=$web ;;
        billing) billing=$writer ;;
        *) return 1 ;;
    esac
}
config_get() {
    case "$1" in
        management) management=mgmt ;;
        customer) customer=$other ;;
        address) address=10.23.1.1 ;;
        *) return 1 ;;
    esac
}
. "$tmp/tls-init"
web=0
writer=0
test -z "$(start_service)"
flag=0
web=1
test -z "$(start_service)"
flag=1
other=client
if start_service; then exit 1; fi
mkdir "$tmp/tls"
touch "$tmp/tls/server.key" "$tmp/tls/server.crt"
other=mgmt
if start_service; then exit 1; fi
other=client
start_service >"$tmp/calls"
grep -Fx 'command /usr/libexec/kahaf/httpsd mgmt client 10.23.1.1' "$tmp/calls"
grep -Fx 'user kahaf' "$tmp/calls"
grep -Fx 'group kahaf' "$tmp/calls"
writer=1
start_service >"$tmp/calls"
grep -Fx 'command /usr/libexec/kahaf/httpsd-billing mgmt client 10.23.1.1' "$tmp/calls"
grep -Fx 'user kahaf' "$tmp/calls"
web=0
test -z "$(start_service)"
echo 'PASS billing selection needs the service and HTTPS gates'
echo 'PASS TLS double opt-in, missing credentials, role separation and identity'

# The traffic collector needs three gates and an explicit customer interface.
grep -q "option traffic '0'" "$dir/kahaf.config"
sh -n "$dir/kahaf-traffic.init"
printf '#!/bin/sh\n' >"$tmp/nft"
sed "s|/etc/kahaf/state|$tmp/state|g;s|/var/run/kahaf-admin|$tmp/run|g;s|/usr/sbin/nft|$tmp/nft|g" \
    "$dir/kahaf-traffic.init" >"$tmp/traffic-init"
config_get_bool() {
    case "$*" in
        'enabled main enabled 0') enabled=$flag ;;
        'billing main billing 0') billing=$writer ;;
        'traffic main traffic 0') traffic=$count ;;
        *) return 1 ;;
    esac
}
config_get() {
    case "$1" in
        management) management=$own ;;
        customer) customer=$other ;;
        *) return 1 ;;
    esac
}
. "$tmp/traffic-init"
test "$USE_PROCD" = 1
own=mgmt
other=client
for gates in '0 0 0' '1 0 0' '1 1 0' '1 0 1' '0 1 1'; do
    set -- $gates
    flag=$1 writer=$2 count=$3
    test -z "$(start_service)"
done
flag=1
writer=1
count=1
if start_service; then exit 1; fi # nft is not executable yet
chmod +x "$tmp/nft"
for pair in 'mgmt mgmt' 'mgmt lo' ' client' 'mgmt '; do
    own=${pair% *}
    other=${pair#* }
    if start_service >"$tmp/calls"; then exit 1; fi
    test ! -s "$tmp/calls"
done
own=mgmt
other=client
start_service >"$tmp/calls"
grep -Fx "command /usr/libexec/kahaf/traffic client $tmp/state $tmp/run" "$tmp/calls"
grep -Fx 'respawn 3600 5 3' "$tmp/calls"
grep -Fx 'limits core=0 0' "$tmp/calls"
if grep -E '^(user|env|file) ' "$tmp/calls"; then exit 1; fi
rm "$tmp/state/billing.db"
if start_service >"$tmp/calls"; then exit 1; fi
test ! -s "$tmp/calls"
test "$(service_triggers)" = kahaf
echo 'PASS traffic collector triple opt-in, separate interfaces and missing store'
