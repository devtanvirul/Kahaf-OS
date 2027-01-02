#!/usr/bin/env bash
# Builds the customer portal and the billing writer as staged for the package
# and runs them with real kernel neighbours in an empty network namespace.
# Needs root for the namespace, Chrome and Playwright.
set -euo pipefail
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
chmod 755 "$tmp"
bash openwrt/stage.sh "$tmp/pkg"
src="$tmp/pkg/src"
mkdir -m 700 "$tmp/lab" "$tmp/unit"
flags=(-std=c11 -Wall -Wextra -Werror -pedantic)
sanitize=(-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -no-pie)
sqlite=${SQLITE_LIB:--lsqlite3}
# The exact list used by the package.
units=()
for unit in $(sed -n '/^PORTAL_UNITS:=/,/[^\\]$/p' openwrt/kahaf-admin/Makefile | tr -d '\\' | sed 's/^PORTAL_UNITS:=//'); do
    units+=("$src/$unit.c")
done
[[ ${#units[@]} == 13 ]]
"${CC:-cc}" "${flags[@]}" "${sanitize[@]}" -I"$src/policy" "$src"/portal/{http,identity,crowd,attempts}.c "${units[@]}" \
    tests/portal/{unit,clock}.c -DCLOCK_MARK='"/nonexistent/clock"' -Wl,--wrap=adjtimex "$sqlite" -o "$tmp/unit-test"
ASAN_OPTIONS=detect_leaks=1 "$tmp/unit-test" "$tmp/unit"
"${CC:-cc}" "${flags[@]}" "${sanitize[@]}" -I"$src/policy" "${units[@]}" "$src/policy/samples.c" tests/portal/words.c "$sqlite" -o "$tmp/words-test"
mkdir -m 700 "$tmp/words"
ASAN_OPTIONS=detect_leaks=1 "$tmp/words-test" "$tmp/words"
portal=("${CC:-cc}" "${flags[@]}" -I"$src/policy" "$src"/portal/*.c "${units[@]}" tests/portal/clock.c
        -DLOOK="\"$src/look\"" -DAFTER_PAGE=4000 -DCLOCK_MARK="\"$tmp/clock\"" -Wl,--wrap=adjtimex)
"${portal[@]}" -O2 "$sqlite" -o "$tmp/portal" &
"${portal[@]}" "${sanitize[@]}" -DNOTICE_AGAIN=4 -DSENT_AGAIN=3 "$sqlite" -o "$tmp/portal-sanitized" &
"${CC:-cc}" "${flags[@]}" "${sanitize[@]}" -DBILLING_WRITER -DCLOCK_TEST_STATUS="\"$tmp/clock-test\"" "$src"/backend/*.c "$src"/policy/*.c \
    "$src"/native/{credentials,service,status}.c "$sqlite" -lcrypto -o "$tmp/billing" &
"${CC:-cc}" "${flags[@]}" -O2 "$src"/backend/*.c "$src"/native/*.c "$sqlite" -lcrypto -o "$tmp/admin" &
"${CC:-cc}" "${flags[@]}" -O2 backend/{billing,storage,registry}.c tests/portal/store.c "$sqlite" -o "$tmp/store" &
# The rules that lead the connection check of a phone to this page.
"${CC:-cc}" "${flags[@]}" -O2 -DLOCK="\"$tmp/lock\"" -DCLOCK_FILE="\"$tmp/rules-clock\"" -Wl,--wrap=split_clock -DGATE_SILENCE=3 \
    -DGATE_ASKING=20 "$src"/enforce/*.c "$src"/traffic/{nft,split,follow}.c "$src"/backend/{billing,storage,registry}.c \
    "$src"/policy/{clock,rates,traffic_state,payqr,payment_note}.c tests/enforce/clock.c "$sqlite" -o "$tmp/policy" &
echo "0 1" >"$tmp/rules-clock"
for job in $(jobs -p); do wait "$job"; done
if grep -aqE '/api/|kahaf_session|Set-Cookie|admin\.verifier|control\.sock|server\.key' "$tmp/portal"; then exit 1; fi
if readelf -d "$tmp/portal" | grep -E 'NEEDED.*(libssl|libcrypto)'; then exit 1; fi
echo 65 >"$tmp/clock-test"  # STA_PLL and STA_UNSYNC, as BusyBox ntpd leaves it.
echo "PASS customer program has no admin route, cookie, credential or crypto dependency"
python=$(command -v python3)
run=(unshare --net --mount -- env PYTHONDONTWRITEBYTECODE=1 "$python" tests/portal/service.py "$tmp" "$(id -u)" "$(id -g)" "$(readlink /proc/self/ns/net)")
if [[ $(id -u) != 0 ]]; then run=(sudo "${run[@]}"); fi
"${run[@]}"
