#!/usr/bin/env bash
# Standalone disposable guest. No SDK, disk images or real network adapters.
set -euo pipefail
cd "$(dirname "$0")/../.."
lab=$PWD/tests/policy
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cc -std=c11 -Wall -Wextra -Werror -O2 backend/{billing,storage,registry}.c \
    "$lab/snapshot.c" "${SQLITE_LIB:--lsqlite3}" -o "$tmp/snapshot"
cd "$tmp"
mkdir extra
./snapshot fixture.db >extra/decisions
install -m 755 "$lab/guest-init" extra/policy-init
install -m 644 "$lab/shared.sh" extra/shared.sh
install -m 644 "$lab/dhcp.sh" extra/dhcp.sh
install -m 755 "$lab/dhcp-hook" dhcp-hook
aarch64-linux-gnu-gcc -std=c11 -Os -Wall -Wextra -Werror -static \
    "$lab/../../policy/leases.c" "$lab/emit.c" -o extra/lease-emit
install -m 644 "$lab/watch.sh" extra/watch.sh
aarch64-linux-gnu-gcc -std=c11 -Os -Wall -Wextra -Werror -static \
    "$lab/../../policy/leases.c" "$lab/../../policy/monitor.c" "$lab/../../policy/source.c" "$lab/watch.c" -o extra/lease-watch
url=https://downloads.openwrt.org/releases/25.12.6/targets/armsr/armv8/openwrt-25.12.6-armsr-armv8
for f in generic-kernel.bin rootfs.cpio.gz; do
    curl -fsSL --retry 3 --max-time 120 "$url-$f" -o "$f"
done
echo '2b9ce48df5536e993ee691339057828488e4a31be9c2bb5d3f6120f1135fcbb0  generic-kernel.bin
3b2650b0ec84980258a28e45c869d7915d7dc33c2b66d850a01f2b1edc761379  rootfs.cpio.gz' | sha256sum -c -
gzip -dc rootfs.cpio.gz >ramdisk
(cd extra; find . -print0 | cpio --null -o --format=newc --owner=0:0) >>ramdisk
sudo unshare --net -- timeout 150s /usr/bin/python3 -I -u "$lab/guest.py"
sudo unshare --net -- timeout 210s /usr/bin/python3 -I -u "$lab/guest.py" shared
