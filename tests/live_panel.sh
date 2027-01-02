#!/usr/bin/env bash
# The packaged panel, writer, collector and customer portal together, with 62
# made-up customers and real forwarded packets in empty network namespaces.
# What the panel shows as speed must be what was sent. Needs root for the
# namespaces, Chrome, Playwright, nftables and iproute2.
#   live_panel.sh             the checks
#   live_panel.sh app         the Rust half of the Android app against it, needs cargo
#   live_panel.sh serve DIR   keeps the lab in DIR running, for screenshots
set -euo pipefail
cd "$(dirname "$0")/.."
mode=${1:-check}
tmp=${2:-$(mktemp -d)}
if [[ $mode != serve ]]; then trap 'rm -rf "$tmp"' EXIT; else rm -rf "$tmp"; mkdir "$tmp"; fi
chmod 755 "$tmp"
bash openwrt/stage.sh "$tmp/pkg"
src="$tmp/pkg/src"
mkdir -m 700 "$tmp/lab"
sql=${SQLITE_LIB:--lsqlite3}
cc=("${CC:-cc}" -std=c11 -Wall -Wextra -Werror -pedantic -O2)
units=()
for unit in $(sed -n '/^PORTAL_UNITS:=/,/[^\\]$/p' openwrt/kahaf-admin/Makefile | tr -d '\\' | sed 's/^PORTAL_UNITS:=//'); do
    units+=("$src/$unit.c")
done
"${cc[@]}" "$src"/backend/*.c "$src"/native/*.c "$sql" -lcrypto -o "$tmp/admin" &
"${cc[@]}" -DBILLING_WRITER -DCLOCK_TEST_STATUS="\"$tmp/clock-test\"" -DCONTROL_DIR="\"$tmp/control\"" -DNEARBY_LEASES="\"$tmp/leases\"" \
    -DSTATUS_ROOT="\"$tmp/root\"" "$src"/backend/*.c "$src"/policy/*.c "$src"/native/{credentials,service,status}.c "$sql" -lcrypto -o "$tmp/billing" &
"${cc[@]}" -DPANEL_LIBRARY -DPANEL_BILLING -DRUNTIME="\"$tmp/lab/run\"" -DTLS_DIR="\"$tmp/lab/tls/\"" -DLOOK="\"$src/look\"" -DASSETS="\"$tmp/assets/\"" \
    "$src"/panel/*.c -lssl -lcrypto -o "$tmp/httpsd" &
"${cc[@]}" -DLOCK="\"$tmp/lock\"" -Wl,--wrap=adjtimex -DTRAFFIC_PERIOD=4 -DTRAFFIC_SETTLE=1 -DTRAFFIC_VERIFY=2 \
    "$src"/traffic/*.c "$src"/policy/{usage,rollup,collector,scheduler,usage_store,traffic_state,hours,live_state}.c \
    tests/traffic/clock.c "$sql" -o "$tmp/traffic" &
"${cc[@]}" -I"$src/policy" "$src"/portal/*.c "${units[@]}" tests/portal/clock.c -DLOOK="\"$src/look\"" -DCLOCK_MARK="\"$tmp/clock\"" -Wl,--wrap=adjtimex "$sql" -o "$tmp/portal" &
"${cc[@]}" -DSESSION_EDITS="\"$tmp/luci/uci-\"" -DCONTROL_DIR="\"$tmp/control\"" -DUCI="\"$tmp/uci\"" -DINIT_DIR="\"$tmp/init\"" \
    -DCONFIG_DIR="\"$tmp/uci-root/config\"" -DKEEP_DIR="\"$tmp/keep\"" -DWIFI_TOOL="\"$tmp/wifi\"" -DDHCP_TOOL="\"$tmp/init/dnsmasq\"" \
    -DFIREWALL_TOOL="\"$tmp/init/firewall\"" -DNETWORK_TOOL="\"$tmp/init/network\"" -DPORTS_TOOL="\"$tmp/init/kahaf-ports\"" \
    -DPORTS_LOCK="\"$tmp/ports.lock\"" -DTC_TOOL="\"$tmp/tc\"" -DREBOOT_TOOL="\"$tmp/reboot\"" \
    "$src"/control/{main,tool,lookup,guard,wifi,radio,guest,reach,dhcp,uplink,schedule,setting,firmware}.c -DFIRMWARE_INBOX="\"$tmp/lab/run/firmware.bin\"" -DFIRMWARE_DIR="\"$tmp/firmware\"" -DSYSUPGRADE="\"$tmp/sysupgrade\"" -DFIRMWARE_LEAST=1024 -o "$tmp/control-helper" &
if [[ $mode == app ]]; then
    (cd mobile/core && cargo build --quiet --locked --release --example ask --target-dir "${CARGO_TARGET_DIR:-target}")
    cp "mobile/core/${CARGO_TARGET_DIR:-target}/release/examples/ask" "$tmp/ask"
fi
"${cc[@]}" tests/customers.c backend/{billing,storage,registry}.c policy/{payment_note,portal_settings,portal_page,portal,rates,guard,leases,payqr,claims,words}.c "$sql" -o "$tmp/customers" &
for job in $(jobs -p); do wait "$job"; done
mkdir "$tmp/assets"
cp "$src/panel/index.html.gz" "$src"/billing/*.gz "$tmp/assets/"
echo 65 >"$tmp/clock-test"
run=(unshare --net --mount -- env PYTHONDONTWRITEBYTECODE=1 "$(command -v python3)" tests/live_panel.py "$tmp" "$(id -u)" "$(id -g)"
     "$(readlink /proc/self/ns/net)" "$mode")
if [[ $(id -u) != 0 ]]; then run=(sudo "${run[@]}"); fi
"${run[@]}"
