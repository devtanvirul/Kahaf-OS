#!/usr/bin/env bash
# Traffic collector. Unit tests with simulated time, then the staged program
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
store=(backend/{billing,storage,registry}.c policy/{usage,rollup,collector,scheduler,usage_store,report}.c)
for mode in release sanitized; do
    extra=(-O2)
    if [[ $mode == sanitized ]]; then extra=("${clean[@]}"); fi
    mkdir -m 700 "$tmp/$mode" "$tmp/$mode-run"
    "${CC:-cc}" "${flags[@]}" "${extra[@]}" traffic/{meter,nft}.c policy/traffic_state.c \
        tests/traffic/meter.c -o "$tmp/meter"
    "$tmp/meter" "$tmp/$mode-run"
    "${CC:-cc}" "${flags[@]}" "${extra[@]}" "${store[@]}" traffic/{recorder,follow}.c tests/traffic/recorder.c \
        "$sql" -o "$tmp/recorder"
    TZ=UTC "$tmp/recorder" "$tmp/$mode" 2>"$tmp/log" || { cat "$tmp/log"; exit 1; }
done
if [[ ${1:-} == unit ]]; then exit 0; fi

bash openwrt/stage.sh "$tmp/pkg"
src="$tmp/pkg/src"
# OpenWrt has no /dev/stdin and its nft refuses rules from a pipe.
cat >"$tmp/nft" <<'EOF'
#!/bin/sh
if [ "$1" = -f ] && { [ "$2" != /proc/self/fd/0 ] || [ ! -f /proc/self/fd/0 ]; }; then
    echo 'nft: not a regular file' >&2
    exit 1
fi
exec /usr/sbin/nft "$@"
EOF
chmod 755 "$tmp/nft"
collector=("$src"/traffic/*.c "$src"/policy/{usage,rollup,collector,scheduler,usage_store,traffic_state}.c)
lock=(-DLOCK="\"$tmp/lock\"")
"${CC:-cc}" "${flags[@]}" -O2 "${lock[@]}" "${collector[@]}" "$sql" -o "$tmp/untouched"
"${CC:-cc}" "${flags[@]}" "${clean[@]}" "${lock[@]}" -DNFT="\"$tmp/nft\"" -Wl,--wrap=adjtimex \
    -DTRAFFIC_PERIOD=4 -DTRAFFIC_SETTLE=1 -DTRAFFIC_VERIFY=2 \
    "${collector[@]}" tests/traffic/clock.c "$sql" -o "$tmp/traffic"
"${CC:-cc}" "${flags[@]}" -O2 backend/{billing,storage,registry}.c tests/traffic/edit.c "$sql" -o "$tmp/edit"
run=(unshare --net -- env PYTHONDONTWRITEBYTECODE=1 "$(command -v python3)" tests/traffic_service.py
     "$tmp" "$(readlink /proc/self/ns/net)")
if [[ $(id -u) != 0 ]]; then run=(sudo "${run[@]}"); fi
"${run[@]}"
