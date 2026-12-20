#!/bin/sh
# Shell contract test with captured procd calls. Does not launch an init system.
set -eu
dir=${1:?package files directory}
grep -q "option enabled '0'" "$dir/kahaf.config"
sh -n "$dir/kahaf.init"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
sed "s|/etc/kahaf/state|$tmp/state|g;s|/var/run/kahaf-admin|$tmp/run|g" "$dir/kahaf.init" > "$tmp/init"
config_load() { test "$1" = kahaf; }
config_get_bool() { test "$*" = 'enabled main enabled 0'; enabled=$flag; }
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
test "$(service_triggers)" = kahaf
test "$(tail -1 "$tmp/calls")" = close
echo 'PASS init contract, opt-in gate, missing state, identity and bounded respawn'
