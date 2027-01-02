#!/usr/bin/env bash
# Builds the package sources exactly as staged and runs them in an empty
# network namespace. Needs root for the namespace, Chrome and Playwright.
set -euo pipefail
# The writer reads its kernel clock status from a file here, because a shared
# test machine must keep its own. The package has no such option.
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
chmod 755 "$tmp"
bash openwrt/stage.sh "$tmp/pkg"
src="$tmp/pkg/src"
mkdir -m 700 "$tmp/lab"
flags=(-std=c11 -Wall -Wextra -Werror -pedantic)
paths=(-DRUNTIME="\"$tmp/lab/run\"" -DTLS_DIR="\"$tmp/lab/tls/\"")
"${CC:-cc}" "${flags[@]}" -O2 "$src"/backend/*.c "$src"/native/*.c "${SQLITE_LIB:--lsqlite3}" -lcrypto -o "$tmp/admin" &
"${CC:-cc}" "${flags[@]}" -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -no-pie -DBILLING_WRITER \
    -DCLOCK_TEST_STATUS="\"$tmp/lab/clock-test\"" -DTRANSFER_IDLE=8 -DCONTROL_DIR="\"$tmp/control\"" -DNEARBY_LEASES="\"$tmp/leases\"" -DDRIVE_STATE_FILE="\"$tmp/drive-state\"" -DPROBE_ROUTES="\"$tmp/uplink-routes\"" -DNEARBY_RADIO="\"$tmp/radio/%s\"" \
    "$src"/backend/*.c "$src"/policy/*.c "$src"/native/{credentials,service,status}.c \
    "${SQLITE_LIB:--lsqlite3}" -lcrypto -o "$tmp/billing" &
"${CC:-cc}" "${flags[@]}" -O2 -DPANEL_LIBRARY "${paths[@]}" -DLOOK="\"$src/look\"" -DASSETS="\"$src/panel/\"" \
    "$src"/panel/*.c -lssl -lcrypto -o "$tmp/httpsd" &
"${CC:-cc}" "${flags[@]}" -O2 "$src"/backend/{billing,storage,registry}.c \
    "$src"/policy/{usage,rollup,collector,scheduler,usage_store,traffic_state}.c tests/traffic/fill.c \
    "${SQLITE_LIB:--lsqlite3}" -o "$tmp/fill" &
"${CC:-cc}" "${flags[@]}" -O2 -DPANEL_LIBRARY -DPANEL_BILLING "${paths[@]}" -DLOOK="\"$src/look\"" -DASSETS="\"$tmp/assets/\"" \
    "$src"/panel/*.c -lssl -lcrypto -o "$tmp/httpsd-billing" &
"${CC:-cc}" "${flags[@]}" -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -no-pie \
    -DSESSION_EDITS="\"$tmp/luci/uci-\"" -DCONTROL_DIR="\"$tmp/control\"" -DUCI="\"$tmp/uci\"" -DINIT_DIR="\"$tmp/init\"" \
    -DCONFIG_DIR="\"$tmp/uci-root/config\"" -DKEEP_DIR="\"$tmp/keep\"" -DWIFI_TOOL="\"$tmp/wifi\"" -DDHCP_TOOL="\"$tmp/init/dnsmasq\"" -DFIREWALL_TOOL="\"$tmp/init/firewall\"" -DROUTES="\"$tmp/routes\"" -DNETWORK_TOOL="\"$tmp/init/network\"" -DUBUS_TOOL="\"$tmp/ubus\"" -DNET_CLASS="\"$tmp/net\"" -DGUARD_WINDOW="(!access(\"$tmp/patient\",F_OK)?60:!access(\"$tmp/browsed\",F_OK)?18:6)" -DPORTS_TOOL="\"$tmp/init/kahaf-ports\"" -DPORTS_LOCK="\"$tmp/ports.lock\"" -DTC_TOOL="\"$tmp/tc\"" -DREBOOT_TOOL="\"$tmp/reboot\"" -DSCHEDULE_CLOCK="\"$tmp/clock\"" \
    "$src"/control/{main,tool,lookup,guard,wifi,radio,guest,reach,dhcp,uplink,schedule,setting,firmware}.c -DFIRMWARE_INBOX="\"$tmp/lab/run/firmware.bin\"" -DFIRMWARE_DIR="\"$tmp/firmware\"" -DSYSUPGRADE="\"$tmp/sysupgrade\"" -DFIRMWARE_LEAST=1024 -o "$tmp/control-helper" &
for job in $(jobs -p); do wait "$job"; done
mkdir "$tmp/assets"
cp "$src/panel/index.html" "$src"/billing/* "$tmp/assets/"
python=$(command -v python3)
run=(unshare --net --mount -- env PYTHONDONTWRITEBYTECODE=1 "$python" tests/billing_panel.py "$tmp" "$(id -u)" "$(id -g)" "$(readlink /proc/self/ns/net)")
if [[ $(id -u) != 0 ]]; then run=(sudo "${run[@]}"); fi
"${run[@]}"
