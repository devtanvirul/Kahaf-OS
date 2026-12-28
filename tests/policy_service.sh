#!/usr/bin/env bash
# Access enforcement. Unit tests with simulated time, then the staged program
# in disposable network namespaces with real nftables and forwarded packets.
# Needs gcc or clang, libsqlite3-dev, nftables, iproute2, python3 and sudo.
# Pass "unit" to skip the part that needs root.
set -euo pipefail
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
# The namespace run leaves files of other users in this directory.
clean_up() { if [[ $(id -u) == 0 ]]; then rm -rf "$tmp"; else sudo rm -rf "$tmp"; fi; }
trap clean_up EXIT
chmod 755 "$tmp"
sql=${SQLITE_LIB:--lsqlite3}
flags=(-std=c11 -Wall -Wextra -Werror -pedantic)
clean=(-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -no-pie)
store=(backend/{billing,storage,registry}.c policy/{clock,rates,traffic_state,payqr,payment_note}.c traffic/follow.c)
for mode in release sanitized; do
    extra=(-O2)
    if [[ $mode == sanitized ]]; then extra=("${clean[@]}"); fi
    mkdir -m 700 "$tmp/$mode"
    "${CC:-cc}" "${flags[@]}" "${extra[@]}" enforce/gate.c traffic/nft.c tests/enforce/gate.c -o "$tmp/gate"
    "$tmp/gate"
    "${CC:-cc}" "${flags[@]}" "${extra[@]}" enforce/share.c traffic/nft.c tests/enforce/share.c -o "$tmp/share"
    "$tmp/share"
    "${CC:-cc}" "${flags[@]}" "${extra[@]}" -DOPEN_PORT=5399 enforce/{open,gate}.c traffic/nft.c policy/{payqr,payment_note}.c tests/enforce/open.c "$sql" -o "$tmp/open"
    mkdir -m 700 "$tmp/$mode-open"
    "$tmp/open" "$tmp/$mode-open"
    "${CC:-cc}" "${flags[@]}" "${extra[@]}" "${store[@]}" enforce/decide.c tests/enforce/decide.c "$sql" -o "$tmp/decide"
    TZ=UTC "$tmp/decide" "$tmp/$mode" 2>"$tmp/log" || { cat "$tmp/log"; exit 1; }
done
if [[ ${1:-} == unit ]]; then exit 0; fi

bash openwrt/stage.sh "$tmp/pkg"
src="$tmp/pkg/src"
units=("$src"/enforce/*.c "$src"/traffic/{nft,split,follow}.c "$src"/backend/{billing,storage,registry}.c
       "$src"/policy/{clock,rates,traffic_state,payqr,payment_note}.c)
lock=(-DLOCK="\"$tmp/lock\"")
"${CC:-cc}" "${flags[@]}" -O2 "${lock[@]}" "${units[@]}" "$sql" -o "$tmp/untouched"
"${CC:-cc}" "${flags[@]}" "${clean[@]}" "${lock[@]}" -Wl,--wrap=split_clock -DCLOCK_FILE="\"$tmp/clock\"" \
    -DGATE_VERIFY=2 -DGATE_SILENCE=3 -DGATE_ASKING=8 -DGATE_PATIENCE=2 -DGATE_RECOVER=8 "${units[@]}" tests/enforce/clock.c "$sql" -o "$tmp/policy"
"${CC:-cc}" "${flags[@]}" -O2 -DLOCK="\"$tmp/traffic-lock\"" -Wl,--wrap=adjtimex \
    -DTRAFFIC_PERIOD=4 -DTRAFFIC_SETTLE=1 -DTRAFFIC_VERIFY=2 "$src"/traffic/*.c \
    "$src"/policy/{usage,rollup,collector,scheduler,usage_store,traffic_state,hours,live_state}.c tests/traffic/clock.c "$sql" -o "$tmp/traffic"
"${CC:-cc}" "${flags[@]}" -O2 backend/{billing,storage,registry}.c policy/rates.c tests/enforce/edit.c "$sql" -o "$tmp/edit"
# The guest makes /dev/null writable for root only, so do the same here.
null='mkdir "$0/dev" && mount -t tmpfs none "$0/dev" && mknod -m 644 "$0/dev/null" c 1 3 &&
    mount --bind "$0/dev/null" /dev/null && exec "$@"'
run=(unshare --net --mount -- sh -c "$null" "$tmp" env PYTHONDONTWRITEBYTECODE=1 "$(command -v python3)" tests/policy_service.py
     "$tmp" "$(readlink /proc/self/ns/net)")
if [[ $(id -u) != 0 ]]; then run=(sudo "${run[@]}"); fi
"${run[@]}"
