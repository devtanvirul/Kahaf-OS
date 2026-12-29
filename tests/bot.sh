#!/usr/bin/env bash
# The Telegram bot of the package against the packaged billing worker, with
# made-up customers and a server that answers like Telegram. Nothing leaves this
# machine: the test build knows another name, port and certificate. Needs root
# for an empty network namespace, and iproute2.
#   bot.sh             the checks
#   bot.sh serve DIR   prints every screen, for a look at the words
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
cc=("${CC:-cc}" -std=c11 -Wall -Wextra -Werror -pedantic)
check=(-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -no-pie)
telegram=(-DBOT_HOST='"localhost"' -DBOT_PORT='"8444"' -DBOT_ROOTS="\"$tmp/roots.crt\"")
"${cc[@]}" -O2 "$src"/backend/*.c "$src"/native/*.c "$sql" -lcrypto -o "$tmp/admin" &
"${cc[@]}" "${check[@]}" -DBILLING_WRITER -DCLOCK_TEST_STATUS="\"$tmp/clock-test\"" -DNEARBY_LEASES="\"$tmp/leases\"" \
    "$src"/backend/*.c "$src"/policy/*.c "$src"/native/{credentials,service,status}.c "$sql" -lcrypto -o "$tmp/billing" &
"${cc[@]}" "${check[@]}" -DPANEL_LIBRARY -DPANEL_BILLING -DPANEL_BOT -DRUNTIME="\"$tmp/lab/run\"" "${telegram[@]}" \
    -ffunction-sections -fdata-sections "$src"/bot/*.c "$src"/panel/adapter.c "$src"/policy/bot_link.c "$src"/backend/admin.c \
    -Wl,--gc-sections -lssl -lcrypto -o "$tmp/bot" &
"${cc[@]}" "${check[@]}" -I"$src" tests/bot_units.c "$src"/bot/{page,json}.c -o "$tmp/units" &
"${cc[@]}" -O2 "$src"/backend/{billing,storage,registry}.c \
    "$src"/policy/{usage,rollup,collector,scheduler,usage_store,traffic_state}.c tests/traffic/fill.c "$sql" -o "$tmp/fill" &
"${cc[@]}" -O2 tests/customers.c backend/{billing,storage,registry}.c policy/{payment_note,portal_settings,portal_page,portal,rates,guard,leases,payqr,claims,words}.c \
    "$sql" -o "$tmp/customers" &
for job in $(jobs -p); do wait "$job"; done
"$tmp/units"
for name in roots strange; do
    openssl req -x509 -newkey ec -pkeyopt ec_paramgen_curve:P-256 -nodes -days 2 -subj /CN=localhost \
        -addext subjectAltName=DNS:localhost -keyout "$tmp/$name.key" -out "$tmp/$name.crt" 2>/dev/null
done
openssl req -x509 -newkey ec -pkeyopt ec_paramgen_curve:P-256 -nodes -days 2 -subj /CN=other.example \
    -addext subjectAltName=DNS:other.example -keyout "$tmp/other.key" -out "$tmp/other.crt" 2>/dev/null
cat "$tmp/other.crt" >>"$tmp/roots.crt"
echo 65 >"$tmp/clock-test"
run=(unshare --net --mount -- env PYTHONDONTWRITEBYTECODE=1 "$(command -v python3)" tests/bot.py "$tmp" "$(id -u)" "$(id -g)"
     "$(readlink /proc/self/ns/net)" "$mode")
if [[ $(id -u) != 0 ]]; then run=(sudo "${run[@]}"); fi
"${run[@]}"
