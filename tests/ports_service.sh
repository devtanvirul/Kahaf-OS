#!/usr/bin/env bash
# Other address servers on the customer network. Unit tests, then the staged
# program in disposable network namespaces with real nftables and a real bridge.
# Needs gcc or clang, nftables, iproute2, python3 and sudo. Pass "unit" to skip
# the part that needs root.
set -euo pipefail
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
clean_up() { if [[ $(id -u) == 0 ]]; then rm -rf "$tmp"; else sudo rm -rf "$tmp"; fi; }
trap clean_up EXIT
chmod 755 "$tmp"
flags=(-std=c11 -Wall -Wextra -Werror -pedantic)
clean=(-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -no-pie)
for mode in release sanitized; do
    extra=(-O2)
    if [[ $mode == sanitized ]]; then extra=("${clean[@]}"); fi
    mkdir -m 700 "$tmp/$mode"
    "${CC:-cc}" "${flags[@]}" "${extra[@]}" ports/rules.c ports/addresses.c traffic/nft.c policy/foreign.c tests/ports/unit.c -o "$tmp/unit"
    "$tmp/unit" "$tmp/$mode"
done
if [[ ${1:-} == unit ]]; then exit 0; fi

bash openwrt/stage.sh "$tmp/pkg"
src="$tmp/pkg/src"
units=("$src"/ports/*.c "$src"/traffic/{nft,split}.c "$src"/policy/foreign.c)
paths=(-DLOCK="\"$tmp/lock\"" -DPORTS_RADIO="\"$tmp/radio/%s\"" -DPORTS_VERIFY=2)
"${CC:-cc}" "${flags[@]}" -O2 "${paths[@]}" "${units[@]}" -o "$tmp/ports-release"
"${CC:-cc}" "${flags[@]}" "${clean[@]}" "${paths[@]}" "${units[@]}" -o "$tmp/ports-sanitized"
# The kernel shows the ports of a bridge under /sys of the same namespace.
run=(unshare --net --mount -- sh -c 'mount -t sysfs none /sys && exec "$@"' sh env PYTHONDONTWRITEBYTECODE=1 "$(command -v python3)"
     tests/ports_service.py "$tmp" "$(readlink /proc/self/ns/net)")
if [[ $(id -u) != 0 ]]; then run=(sudo "${run[@]}"); fi
"${run[@]}"

# The answers of dnsmasq, with the option that kahaf-ports.init sets.
dnsmasq=$(PATH="$PATH:/usr/sbin" command -v dnsmasq || true)
if [[ -z $dnsmasq ]]; then echo "SKIP access point with a DHCP server for emergencies, and a restart of the router: no dnsmasq"; exit 0; fi
run=(unshare --net --mount -- env PYTHONDONTWRITEBYTECODE=1 "$(command -v python3)" tests/access_point.py "$tmp" "$dnsmasq" "$(readlink /proc/self/ns/net)")
if [[ $(id -u) != 0 ]]; then run=(sudo "${run[@]}"); fi
"${run[@]}"

# Who had which address before the router restarted, with the program and the
# start script of the package.
run=(unshare --net --mount -- sh -c 'mount -t sysfs none /sys && exec "$@"' sh env PYTHONDONTWRITEBYTECODE=1 "$(command -v python3)"
     tests/addresses.py "$tmp" "$dnsmasq" "$(readlink /proc/self/ns/net)")
if [[ $(id -u) != 0 ]]; then run=(sudo "${run[@]}"); fi
"${run[@]}"
