#!/bin/sh
# Shell contract test with captured procd calls. Does not launch an init system.
set -eu
dir=${1:?package files directory}
grep -q "option enabled '0'" "$dir/kahaf.config"
grep -q "option billing '0'" "$dir/kahaf.config"
sh -n "$dir/kahaf.init"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
sed "s|/etc/kahaf/state|$tmp/state|g;s|/var/run/kahaf-admin|$tmp/run|g;s|/usr/libexec/rpcd/kahaf|$tmp/helper|g" "$dir/kahaf.init" > "$tmp/init"
# The root helper takes the private folder over before anything starts.
printf '#!/bin/sh\n[ "$*" = repair ] || exit 9\ncat "%s"\nexit "$(cat "%s")"\n' "$tmp/says" "$tmp/code" > "$tmp/helper"
chmod 755 "$tmp/helper"
: > "$tmp/says"; echo 0 > "$tmp/code"; : > "$tmp/log"
logger() { echo "$*" >> "$tmp/log"; }
config_load() { test "$1" = kahaf; }
config_get_bool() {
    case "$*" in
        'enabled main enabled 0') enabled=$flag ;;
        'billing main billing 0') billing=$writer ;;
        *) return 1 ;;
    esac
}
links=
config_get() {
    case "$*" in
        'management main management') management=${links%%,*} ;;
        'customer main customer') customer=${links#*,}; customer=${customer%%,*} ;;
        'wan main wan') wan=${links##*,} ;;
        *) return 1 ;;
    esac
}
writer=0
procd_open_instance() { echo open; }
procd_set_param() { echo "$*"; }
procd_close_instance() { echo close; }
procd_add_reload_trigger() { echo "$*"; }
# A new package replaces the running program: procd compares this one file.
follows() { test "$(grep '^file ' "$tmp/calls")" = "file /usr/libexec/kahaf/$1"; }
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
follows admin
grep -Fx 'user kahaf' "$tmp/calls"
grep -Fx 'group kahaf' "$tmp/calls"
grep -Fx 'respawn 60 5 5' "$tmp/calls"
test ! -s "$tmp/log"
echo 'given back' > "$tmp/says"
start_service > "$tmp/calls"
grep -Fx -- '-t kahaf given back' "$tmp/log"
echo 1 > "$tmp/code"
start_service > "$tmp/calls"
grep -Fx -- '-t kahaf -p daemon.err Cannot take over /etc/kahaf' "$tmp/log"
: > "$tmp/says"; echo 0 > "$tmp/code"
writer=1
start_service > "$tmp/calls"
grep -Fx "command /usr/libexec/kahaf/billing service $tmp/state $tmp/run" "$tmp/calls"
follows billing
test "$(grep -c '^command ' "$tmp/calls")" = 1
# Overview device names are optional, ordered and never gate the service.
links=br-lan,client,wan
start_service > "$tmp/named"
grep -Fx "command /usr/libexec/kahaf/billing service $tmp/state $tmp/run br-lan client wan" "$tmp/named"
links=,,pppoe-wan
start_service > "$tmp/named"
grep -Fx "command /usr/libexec/kahaf/billing service $tmp/state $tmp/run - - pppoe-wan" "$tmp/named"
links=
grep -Fx 'user kahaf' "$tmp/calls"
flag=0
test -z "$(start_service)"
flag=1
test "$(service_triggers)" = kahaf
test "$(tail -1 "$tmp/calls")" = close
echo 'PASS init contract, opt-in gate, missing state, identity and bounded respawn'

# Separate HTTPS daemon requires both gates, explicit L3 roles and key material.
grep -q "option https '0'" "$dir/kahaf.config"
grep -q "option remote '0'" "$dir/kahaf.config"
sh -n "$dir/kahaf-https.init"
sed "s|/etc/kahaf/tls|$tmp/tls|g;s|/etc/kahaf/remote|$tmp/remote|g" "$dir/kahaf-https.init" >"$tmp/tls-init"
config_get_bool() {
    case "$1" in
        enabled) enabled=$flag ;;
        https) https=$web ;;
        billing) billing=$writer ;;
        remote) remote=$tunnel ;;
        *) return 1 ;;
    esac
}
config_get() {
    case "$1" in
        management) management=mgmt ;;
        customer) customer=$other ;;
        address) address=10.23.1.1 ;;
        place) place=$there ;;
        *) return 1 ;;
    esac
}
. "$tmp/tls-init"
tunnel=0
there=10.99.0.1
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
follows httpsd
grep -Fx 'user kahaf' "$tmp/calls"
grep -Fx 'group kahaf' "$tmp/calls"
writer=1
start_service >"$tmp/calls"
grep -Fx 'command /usr/libexec/kahaf/httpsd-billing mgmt client 10.23.1.1' "$tmp/calls"
follows httpsd-billing
grep -Fx 'user kahaf' "$tmp/calls"
# The tunnel adds a second listener. Whatever is wrong with it, the first stays.
one() { start_service >"$tmp/calls"; test "$(grep -c '^command ' "$tmp/calls")" = 1; grep -Fxq 'command /usr/libexec/kahaf/httpsd-billing mgmt client 10.23.1.1' "$tmp/calls"; }
tunnel=1
one
mkdir -p "$tmp/remote/tls"
touch "$tmp/remote/tls/server.key"
one
touch "$tmp/remote/tls/server.crt"
start_service >"$tmp/calls"
test "$(grep -c '^command ' "$tmp/calls")" = 2
grep -Fx 'command /usr/libexec/kahaf/httpsd-billing mgmt client 10.23.1.1' "$tmp/calls"
grep -Fx 'command /usr/libexec/kahaf/httpsd-billing ztkahaf client 10.99.0.1 remote' "$tmp/calls"
test "$(grep -Fxc 'user kahaf' "$tmp/calls")" = 2
for there in 10.23.1.1 ''; do one; done
there=10.99.0.1
tunnel=0
one
tunnel=1
echo 'PASS remote listener: off by default, own certificate, never on a known network, never stops the first'
web=0
test -z "$(start_service)"
echo 'PASS billing selection needs the service and HTTPS gates'
echo 'PASS TLS double opt-in, missing credentials, role separation and identity'

# The folder that the zerotier package needs exists before its own start (90).
sh -n "$dir/kahaf-tunnel.init"
sed "s|/var/lib|$tmp/var/lib|g" "$dir/kahaf-tunnel.init" >"$tmp/tunnel-init"
(
    uci() { test "$*" = '-q get kahaf.main.remote' && echo "$tunnel"; }
    . "$tmp/tunnel-init"
    test "$START" -lt 90
    tunnel=0
    start && test ! -e "$tmp/var"
    tunnel=1
    start && start && test -d "$tmp/var/lib"
)
echo 'PASS tunnel folder: before zerotier, only when switched on'

# LuCI from outside needs both switches and the certificate of the tunnel.
grep -q "option remote_luci '0'" "$dir/kahaf.config"
sh -n "$dir/kahaf-luci.init"
sed "s|/etc/kahaf/remote|$tmp/remote|g;s|/usr/sbin/nft|$tmp/nft-luci|g" "$dir/kahaf-luci.init" >"$tmp/luci-init"
printf '#!/bin/sh\necho "$*" >>"%s"\nexit 1\n' "$tmp/luci-nft" >"$tmp/nft-luci"
chmod 755 "$tmp/nft-luci"
config_get_bool() {
    case "$*" in
        'remote main remote 0') remote=$tunnel ;;
        'luci main remote_luci 0') luci=$open ;;
        *) return 1 ;;
    esac
}
. "$tmp/luci-init"
for gates in '0 0' '0 1' '1 0'; do
    set -- $gates
    tunnel=$1 open=$2
    test -z "$(start_service)"
done
tunnel=1 open=1
start_service >"$tmp/calls"
grep -Fx 'command /usr/libexec/rpcd/kahaf luci' "$tmp/calls"
grep -Fx 'file /usr/libexec/rpcd/kahaf' "$tmp/calls"
grep -Fx 'respawn 60 5 5' "$tmp/calls"
mv "$tmp/remote/tls/server.key" "$tmp/remote/tls/away"
test -z "$(start_service)"
mv "$tmp/remote/tls/away" "$tmp/remote/tls/server.key"
service_stopped
test "$(cat "$tmp/luci-nft")" = 'delete table inet kahaf_luci'
test "$(service_triggers)" = kahaf
echo 'PASS LuCI from outside: off by default, two switches, certificate and cleanup'

# Certificates are looked after while the panel is on, whatever else is off.
sh -n "$dir/kahaf-renewal.init"
config_get_bool() {
    case "$*" in
        'enabled main enabled 0') enabled=$flag ;;
        'https main https 0') https=$web ;;
        *) return 1 ;;
    esac
}
. "$dir/kahaf-renewal.init"
for gates in '0 0' '0 1' '1 0'; do
    set -- $gates
    flag=$1 web=$2
    test -z "$(start_service)"
done
flag=1 web=1
start_service >"$tmp/calls"
grep -Fx 'command /usr/libexec/rpcd/kahaf renewal' "$tmp/calls"
grep -Fx 'file /usr/libexec/rpcd/kahaf' "$tmp/calls"
test "$(service_triggers)" = kahaf
echo 'PASS certificate renewal: runs with the panel'

# The Telegram bot runs with the billing worker and never as root.
sh -n "$dir/kahaf-bot.init"
sed "s|/etc/kahaf/state|$tmp/state|g;s|/var/run/kahaf-admin|$tmp/run|g" "$dir/kahaf-bot.init" >"$tmp/bot-init"
config_get_bool() {
    case "$*" in
        'enabled main enabled 0') enabled=$flag ;;
        'billing main billing 0') billing=$writer ;;
        *) return 1 ;;
    esac
}
. "$tmp/bot-init"
for gates in '0 0' '0 1' '1 0'; do
    set -- $gates
    flag=$1 writer=$2
    test -z "$(start_service)"
done
flag=1 writer=1
mv "$tmp/state/billing.db" "$tmp/state/moved"
if start_service; then exit 1; fi
mv "$tmp/state/moved" "$tmp/state/billing.db"
start_service >"$tmp/calls"
grep -Fx "command /usr/libexec/kahaf/bot $tmp/state $tmp/run" "$tmp/calls"
follows bot
grep -Fx 'user kahaf' "$tmp/calls"
grep -Fx 'group kahaf' "$tmp/calls"
grep -Fx 'limits core=0 0' "$tmp/calls"
test "$(service_triggers)" = kahaf
echo 'PASS Telegram bot: with the billing worker only, its own identity'

# Copies for Google Drive run only after the owner has set them up.
sh -n "$dir/kahaf-drive.init"
sed "s|/etc/kahaf-drive|$tmp/drive|g" "$dir/kahaf-drive.init" >"$tmp/drive-init"
. "$tmp/drive-init"
test -z "$(start_service)"
mkdir "$tmp/drive" && touch "$tmp/drive/config"
start_service >"$tmp/calls"
grep -Fx 'command /usr/libexec/rpcd/kahaf-drive serve' "$tmp/calls"
grep -Fx 'file /usr/libexec/rpcd/kahaf-drive' "$tmp/calls"
grep -Fx 'limits core=0 0' "$tmp/calls"
grep -Fxq /etc/kahaf-drive "$dir/kahaf.keep"
echo 'PASS copies for Google Drive: only after the setup, kept by an upgrade'

# The customer portal needs three gates and its own interface and address.
grep -q "option portal '0'" "$dir/kahaf.config"
sh -n "$dir/kahaf-portal.init"
sed "s|/etc/kahaf/state|$tmp/state|g" "$dir/kahaf-portal.init" >"$tmp/portal-init"
config_get_bool() {
    case "$*" in
        'enabled main enabled 0') enabled=$flag ;;
        'billing main billing 0') billing=$writer ;;
        'portal main portal 0') portal=$notice ;;
        *) return 1 ;;
    esac
}
config_get() {
    case "$*" in
        'management main management') management=$first ;;
        'customer main customer') customer=$other ;;
        'address main address') address=10.23.1.1 ;;
        'customer_address main customer_address') customer_address=$place ;;
        'port main portal_port 8080') port=8080 ;;
        'leases main portal_leases /tmp/dhcp.leases') leases=/tmp/dhcp.leases ;;
        'mode main mode kahaf') mode=${saved_mode:-kahaf} ;;
        *) return 1 ;;
    esac
}
. "$tmp/portal-init"
first=mgmt
other=client
place=10.23.2.1
for gates in '0 1 1' '1 0 1' '1 1 0' '0 0 0'; do
    set -- $gates
    flag=$1 writer=$2 notice=$3
    test -z "$(start_service)"
done
flag=1 writer=1 notice=1
for bad in 'mgmt mgmt 10.23.2.1' 'mgmt lo 10.23.2.1' 'lo client 10.23.2.1' 'mgmt client 10.23.1.1'; do
    set -- $bad
    first=$1 other=$2 place=$3
    if start_service; then exit 1; fi
done
first=mgmt other=client place=10.23.2.1
for name in first other place; do
    eval "kept=\$$name $name="
    if start_service; then exit 1; fi
    eval "$name=\$kept"
done
mv "$tmp/state/billing.db" "$tmp/state/moved"
if start_service; then exit 1; fi
mv "$tmp/state/moved" "$tmp/state/billing.db"
start_service >"$tmp/calls"
saved_mode=openwrt
test -z "$(start_service)" # paused, with every gate open
saved_mode=
grep -Fx "command /usr/libexec/kahaf/portal client mgmt 10.23.2.1 8080 /tmp/dhcp.leases $tmp/state" "$tmp/calls"
follows portal
grep -Fx 'user kahaf' "$tmp/calls"
grep -Fx 'group kahaf' "$tmp/calls"
grep -Fx 'respawn 60 5 5' "$tmp/calls"
test "$(service_triggers)" = kahaf
if grep -Eq 'nft|iptables|fw4|uci (set|add|commit)|dnsmasq|ip (addr|link|route)' "$tmp/portal-init"; then exit 1; fi
echo 'PASS portal triple opt-in, separate interface and address, missing store and identity'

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
        keep) keep=${months:-0} ;;
        mode) mode=${saved_mode:-kahaf} ;;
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
grep -Fx "command /usr/libexec/kahaf/traffic client $tmp/state $tmp/run 0" "$tmp/calls"
follows traffic
months=24
start_service | grep -Fx "command /usr/libexec/kahaf/traffic client $tmp/state $tmp/run 24"
grep -Fx 'respawn 60 5 5' "$tmp/calls"
grep -Fx 'limits core=0 0' "$tmp/calls"
if grep -E '^(user|env) ' "$tmp/calls"; then exit 1; fi
rm "$tmp/state/billing.db"
if start_service >"$tmp/calls"; then exit 1; fi
test ! -s "$tmp/calls"
test "$(service_triggers)" = kahaf
echo 'PASS traffic collector triple opt-in, separate interfaces and missing store'

# Access enforcement has the same gates. A closed gate also removes rules that
# a killed service left behind, and nothing else.
grep -q "option policy '0'" "$dir/kahaf.config"
sh -n "$dir/kahaf-policy.init"
touch "$tmp/state/billing.db"
printf '#!/bin/sh\necho "$*" >>"%s"\n' "$tmp/nft-calls" >"$tmp/nft"
chmod -x "$tmp/nft"
sed "s|/etc/kahaf/state|$tmp/state|g;s|/var/run/kahaf-admin|$tmp/run|g;s|/usr/sbin/nft|$tmp/nft|g;s|/sbin/tc|$tmp/tc|g" \
    "$dir/kahaf-policy.init" >"$tmp/policy-init"
config_get_bool() {
    case "$*" in
        'enabled main enabled 0') enabled=$flag ;;
        'billing main billing 0') billing=$writer ;;
        'policy main policy 0') policy=$gate ;;
        'portal main portal 0') portal=${notice:-0} ;;
        *) return 1 ;;
    esac
}
config_get() {
    case "$*" in
        'management main management') management=$own ;;
        'customer main customer') customer=$other ;;
        'mode main mode kahaf') mode=${saved_mode:-kahaf} ;;
        'line main line 0 0') line=${shared-0 0} ;;
        'address main customer_address') address=$place ;;
        'port main portal_port 8080') port=8080 ;;
        *) return 1 ;;
    esac
}
. "$tmp/policy-init"
test "$USE_PROCD" = 1
own=mgmt
other=client
notice=0
cleared=$(printf 'delete table netdev kahaf_policy\ndelete table netdev kahaf_share')
flag=1 writer=1 gate=0
test -z "$(start_service)" # a closed gate works without nft
gate=1
if start_service; then exit 1; fi # nft is not executable yet
chmod +x "$tmp/nft"
for gates in '0 0 0' '1 0 0' '1 1 0' '1 0 1' '0 1 1'; do
    set -- $gates
    flag=$1 writer=$2 gate=$3
    rm -f "$tmp/nft-calls"
    test -z "$(start_service)"
    test "$(cat "$tmp/nft-calls")" = "$cleared"
done
flag=1 writer=1 gate=1 saved_mode=openwrt
rm "$tmp/nft-calls"
test -z "$(start_service)"
test "$(cat "$tmp/nft-calls")" = "$cleared"
saved_mode=
rm "$tmp/nft-calls"
for pair in 'mgmt mgmt' 'mgmt lo' ' client' 'mgmt '; do
    own=${pair% *}
    other=${pair#* }
    if start_service >"$tmp/calls"; then exit 1; fi
    test ! -s "$tmp/calls"
done
own=mgmt
other=client
start_service >"$tmp/calls"
grep -Fx "command /usr/libexec/kahaf/policy client $tmp/state $tmp/run" "$tmp/calls"
notice=1 place= # the notice page has no address yet
start_service >"$tmp/calls"
grep -Fx "command /usr/libexec/kahaf/policy client $tmp/state $tmp/run" "$tmp/calls"
place=10.23.2.1
start_service >"$tmp/calls"
grep -Fx "command /usr/libexec/kahaf/policy client $tmp/state $tmp/run 10.23.2.1 8080" "$tmp/calls"
shared='90 45'
start_service >"$tmp/calls"
grep -Fx "command /usr/libexec/kahaf/policy client $tmp/state $tmp/run 10.23.2.1 8080 share 90 45" "$tmp/calls"
notice=0
for shared in '0 9999' '20 0'; do
    start_service >"$tmp/calls"
    grep -Fx "command /usr/libexec/kahaf/policy client $tmp/state $tmp/run share $shared" "$tmp/calls"
done
for shared in '' '0 0' '90' '90 45 1' '90  45' ' 90 45' '90 ' '-9 45' '90 4x' '10000 45' '90 10000' '9.5 4' '* *' '090 45' '90 045'; do
    start_service >"$tmp/calls"
    grep -Fx "command /usr/libexec/kahaf/policy client $tmp/state $tmp/run" "$tmp/calls"
done
follows policy
grep -Fx 'respawn 3600 5 0' "$tmp/calls" # never give up
grep -Fx 'limits core=0 0' "$tmp/calls"
if grep -E '^(user|env) ' "$tmp/calls"; then exit 1; fi
rm "$tmp/state/billing.db"
if start_service >"$tmp/calls"; then exit 1; fi
test ! -s "$tmp/calls"
test ! -e "$tmp/nft-calls" # an open gate never opens access by itself
service_stopped
test "$(cat "$tmp/nft-calls")" = "$cleared"
test ! -e "$tmp/tc-calls"
# Only queues with our own handle go, on whatever interface they are.
cat >"$tmp/tc" <<EOF
#!/bin/sh
if [ "\$2" = show ]; then
    echo 'qdisc noqueue 0: dev lo root refcnt 2 '
    echo 'qdisc htb 4b41: dev pppoe-wan root refcnt 2 r2q 10 default 0'
    echo 'qdisc fq_codel 8001: dev pppoe-wan parent 4b41:1 limit 256p'
    echo 'qdisc htb 1: dev lan1 root refcnt 2 r2q 10 default 0'
    echo 'qdisc htb 4b41: dev br-customer root refcnt 2 r2q 10 default 0'
else echo "\$*" >>"$tmp/tc-calls"; fi
EOF
chmod +x "$tmp/tc"
service_stopped
test "$(cat "$tmp/tc-calls")" = "$(printf 'qdisc del dev pppoe-wan root\nqdisc del dev br-customer root')"
test "$(service_triggers)" = kahaf
echo 'PASS access enforcement triple opt-in, separate interfaces, unlimited restarts and cleanup'

# Other address servers. On with billing and a customer network, off by one option.
grep -q "option ports '1'" "$dir/kahaf.config"
sh -n "$dir/kahaf-ports.init"
printf '#!/bin/sh\n[ "$*" != "-q changes dhcp" ] || cat "%s"\n[ "$2" = changes ] || echo "$*" >>"%s"\n' "$tmp/changes" "$tmp/uci-calls" >"$tmp/uci"
printf '#!/bin/sh\necho "dnsmasq $*" >>"%s"\n' "$tmp/uci-calls" >"$tmp/dnsmasq"
chmod +x "$tmp/uci" "$tmp/dnsmasq"
: >"$tmp/changes"
sed "s|/etc/kahaf/state|$tmp/state|g;s|/var/run/kahaf-admin|$tmp/run|g;s|/usr/sbin/nft|$tmp/nft|g;s|/sbin/uci|$tmp/uci|g;s|/etc/init.d/dnsmasq|$tmp/dnsmasq|g;s|/etc/kahaf-control|$tmp/pending|g" \
    "$dir/kahaf-ports.init" >"$tmp/ports-init"
config_load() { return 0; }
config_get_bool() {
    case "$*" in
        'enabled main enabled 0') enabled=$flag ;;
        'billing main billing 0') billing=$writer ;;
        'ports main ports 1') ports=$gate ;;
        'ignore '*' ignore 0') eval "ignore=\${$2_ignore:-0}" ;;
        *) return 1 ;;
    esac
}
# Three interfaces and their pools. cfg2 is the customer network.
config_foreach() {
    if [ "$2" = interface ]; then for each in home shop away; do $1 $each; done
    elif [ "$2" = dnsmasq ]; then $1 cfg0
    else for each in cfg1 cfg2 cfg3; do $1 $each; done; fi
}
config_get() {
    case "$*" in
        'management main management') management=$own ;;
        'customer main customer') customer=$other ;;
        'mode main mode kahaf') mode=${saved_mode:-kahaf} ;;
        'device home device') device=br-lan ;;
        'device shop device') device=client ;;
        'device away device') device= ;;
        'interface cfg1 interface') interface=home ;;
        'interface cfg2 interface') interface=shop ;;
        'interface cfg3 interface') interface=away ;;
        'dynamic '*' dhcpv4 server') eval "dynamic=\${$2_dhcpv4:-server}" ;;
        'force '*' force') eval "force=\${$2_force:-}" ;;
        'noping cfg0 noping') noping=${cfg0_noping:-} ;;
        *) return 1 ;;
    esac
}
. "$tmp/ports-init"
own=mgmt other=client flag=1 writer=1 gate=1 saved_mode=
runs() { start_service >"$tmp/calls"; grep -Fxq "command /usr/libexec/kahaf/ports client $tmp/state $tmp/run $1 /tmp/dhcp.leases" "$tmp/calls"; }
for gates in '0 1 1' '1 0 1' '1 1 0'; do
    set -- $gates
    flag=$1 writer=$2 gate=$3
    rm -f "$tmp/nft-calls"
    test -z "$(start_service)"
    test "$(cat "$tmp/nft-calls")" = 'delete table netdev kahaf_ports'
done
flag=1 writer=1 gate=1 saved_mode=openwrt
test -z "$(start_service)"
saved_mode= other=
test -z "$(start_service)" # no customer network yet is no fault
for other in mgmt lo; do if start_service >"$tmp/calls"; then exit 1; fi; done
other=client
test ! -e "$tmp/uci-calls"
runs block
test "$(cat "$tmp/uci-calls")" = "$(printf -- '-q set dhcp.cfg2.force=1\n-q set dhcp.cfg0.noping=1\n-q commit dhcp\ndnsmasq reload')"
rm "$tmp/uci-calls"
# The owner's own choice, unsaved changes and an unconfirmed one stay as they are.
cfg2_force=0; cfg0_noping=0; runs block
cfg0_noping=; runs block; cfg2_force=
test "$(cat "$tmp/uci-calls")" = "$(printf -- '-q set dhcp.cfg0.noping=1\n-q commit dhcp\ndnsmasq reload')"
rm "$tmp/uci-calls"
echo "dhcp.lan.start='5'" >"$tmp/changes"; runs block; : >"$tmp/changes"
mkdir "$tmp/pending"; runs block; rmdir "$tmp/pending"
# Where this router gives out no addresses, another one is wanted.
cfg2_ignore=1; runs watch; cfg2_ignore=
cfg2_dhcpv4=disabled; runs watch; cfg2_dhcpv4=
test ! -e "$tmp/uci-calls"
follows ports
grep -Fx 'respawn 3600 5 0' "$tmp/calls"
rm -f "$tmp/nft-calls"
service_stopped
test "$(cat "$tmp/nft-calls")" = 'delete table netdev kahaf_ports'
test "$(service_triggers)" = 'kahaf network dhcp'
echo 'PASS other address servers: gates, own pool, force, answers at once and cleanup'
config_load() { test "$1" = kahaf; }

# Who had which address, put back before dnsmasq starts at 19.
sh -n "$dir/kahaf-addresses.init"
sed "s|/tmp/dhcp.leases|$tmp/leases|g;s|/etc/kahaf/state|$tmp/state|g" "$dir/kahaf-addresses.init" >"$tmp/addresses-init"
. "$tmp/addresses-init"
test "$START" -lt 19
flag=1 gate=1
boot; test ! -e "$tmp/leases" # nothing saved yet
now=$(date +%s)
cat >"$tmp/state/addresses" <<EOF
$((now + 60)) 50:c7:bf:00:05:01 10.66.0.21 shop 01:50:c7:bf:00:05:01
$((now + 90000)) 50:c7:bf:00:05:02 10.66.0.22 * *
$((now - 10000)) 50:c7:bf:00:05:03 10.66.0.23 * *
$((now - 20000)) 50:c7:bf:00:05:04 10.66.0.24 * *
0 50:c7:bf:00:05:05 10.66.0.25 * *
$((now + 60)) 50:c7:bf:00:05:06 10.66.0.21 * *
$((now + 60)) 50:c7:bf:00:05:01 10.66.0.26 * *
$((now + 60)) 50:c7:bf:00:05 10.66.0.27 * *
$((now + 60)) 50:c7:bf:00:05:07 name * *
x 50:c7:bf:00:05:08 10.66.0.28 * *
$((now + 60)) 50:c7:bf:00:05:09 10.66.0.29 *
EOF
for gates in '0 1' '1 0'; do
    set -- $gates
    flag=$1 gate=$2
    boot; test ! -e "$tmp/leases"
done
flag=1 gate=1
start; stop; test ! -e "$tmp/leases" # only while the router starts
boot
test "$(cut -d' ' -f2- "$tmp/leases")" = "$(sed -n '1,3p;5p' "$tmp/state/addresses" | cut -d' ' -f2-)"
# Twelve hours for everybody, a later end and no end stay.
{ read -r a _; read -r b _; read -r c _; read -r d _; } <"$tmp/leases"
test "$a" -ge $((now + 43200)) && test "$a" -le $((now + 43260)) && test "$b" = $((now + 90000)) && test "$c" = "$a" && test "$d" = 0
echo own >"$tmp/leases"; boot; test "$(cat "$tmp/leases")" = own
rm "$tmp/leases"; mv "$tmp/state/addresses" "$tmp/elsewhere"; ln -s "$tmp/elsewhere" "$tmp/state/addresses"
boot; test ! -e "$tmp/leases"
rm "$tmp/state/addresses" "$tmp/elsewhere"
echo 'PASS addresses after a restart: gates, only at boot, times, and nothing but real rows'

# Service control has the same gates and no interface to name.
grep -q "option control '0'" "$dir/kahaf.config"
sh -n "$dir/kahaf-control.init"
grep -q "option network '0'" "$dir/kahaf.config"
sed "s|/etc/kahaf/state|$tmp/state|g;s|/etc/kahaf-control |$tmp/keep |g;s#|| /usr/libexec/kahaf/control#|| $tmp/recover#" \
    "$dir/kahaf-control.init" >"$tmp/control-init"
printf '#!/bin/sh\necho "$*" >>"%s"\n' "$tmp/recovered" >"$tmp/recover"
chmod +x "$tmp/recover"
config_get_bool() {
    case "$*" in
        'enabled main enabled 0') enabled=$flag ;;
        'billing main billing 0') billing=$writer ;;
        'control main control 0') control=$gate ;;
        *) return 1 ;;
    esac
}
. "$tmp/control-init"
test "$USE_PROCD" = 1
touch "$tmp/state/billing.db"
for gates in '0 0 0' '1 0 0' '1 1 0' '1 0 1' '0 1 1'; do
    set -- $gates
    flag=$1 writer=$2 gate=$3
    test -z "$(start_service)"
done
test ! -e "$tmp/recovered"
mkdir "$tmp/keep"
test -z "$(start_service)" # a closed gate still brings unconfirmed Wi-Fi back
test "$(cat "$tmp/recovered")" = recover
flag=1 writer=1 gate=1
start_service >"$tmp/calls"
test "$(cat "$tmp/recovered")" = recover
grep -Fx "command /usr/libexec/kahaf/control $tmp/state" "$tmp/calls"
follows control
grep -Fx 'respawn 60 5 5' "$tmp/calls"
grep -Fx 'limits core=0 0' "$tmp/calls"
if grep -E '^(user|env) ' "$tmp/calls"; then exit 1; fi
rm "$tmp/state/billing.db"
if start_service >"$tmp/calls"; then exit 1; fi
test ! -s "$tmp/calls"
test "$(service_triggers)" = kahaf
echo 'PASS service control triple opt-in and missing store'
