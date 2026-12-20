#!/usr/bin/env bash
# Invoked by the SDK check with disposable inputs only. No IP network or disks.
set -euo pipefail
lab=$(cd "$(dirname "$0")" && pwd)
payload=$1
libs=$2
state=$3
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cc=$(find staging_dir/toolchain-*/bin -name "aarch64*-gcc" | head -1)
export STAGING_DIR=$PWD/staging_dir
"$cc" -Os "$lab/probe.c" -o "$tmp/probe"
cd "$tmp"
url=https://downloads.openwrt.org/releases/25.12.6/targets/armsr/armv8/openwrt-25.12.6-armsr-armv8
fetch() {
    curl -fsSL --retry 3 --max-time 120 "$url-$1" -o "$1"
    echo "$2  $1" | sha256sum -c -
}
fetch generic-kernel.bin 2b9ce48df5536e993ee691339057828488e4a31be9c2bb5d3f6120f1135fcbb0
fetch rootfs.cpio.gz 3b2650b0ec84980258a28e45c869d7915d7dc33c2b66d850a01f2b1edc761379
mkdir -p extra/etc/kahaf extra/usr/lib
cp -a "$payload"/. extra/
cp -a "$state" extra/etc/kahaf/state
cp "$libs"/lib/lib{crypto.so.3,sqlite3.so.0,z.so.1} extra/usr/lib/
install -m 755 "$lab/init" extra/kahaf-lab
install -m 755 probe extra/probe
gzip -dc rootfs.cpio.gz > ramdisk
(cd extra; find . -print0 | cpio --null -o --format=newc --owner=0:0) >>ramdisk
gzip -1 ramdisk
timeout 150s qemu-system-aarch64 -machine virt -cpu cortex-a53 -m 512M \
    -display none -serial stdio -monitor none -no-reboot -nic none \
    -device virtio-rng-device -kernel generic-kernel.bin -initrd ramdisk.gz \
    -append 'console=ttyAMA0 rdinit=/kahaf-lab kahaf_lab=1 panic=1 quiet' >console 2>&1 || {
    tail -60 console
    exit 1
}
tail -40 console
grep -q '^KAHAF_AUTO_RESPAWN ' console
grep -q '^KAHAF_LAB_PASS' console
