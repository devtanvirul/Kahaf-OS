#!/usr/bin/env bash
# Starts the file system of a finished image twice in an emulated machine:
# first empty, then with the settings that the first start saved, as after an
# upgrade that keeps them. Radio and flash of the router are not emulated.
# Usage, as root: image.sh ROOTFS PROBE
set -euo pipefail
rootfs=$1 probe=$2
lab=$(cd "$(dirname "$0")" && pwd)
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cd "$tmp"
url=https://downloads.openwrt.org/releases/25.12.6/targets/armsr/armv8/openwrt-25.12.6-armsr-armv8
curl -fsSL --retry 3 --max-time 120 "$url-generic-kernel.bin" -o kernel
echo '2b9ce48df5536e993ee691339057828488e4a31be9c2bb5d3f6120f1135fcbb0  kernel' | sha256sum -c -
cp -a "$rootfs" test
# These modules belong to the kernel of the router, not to the emulated one.
rm -rf test/lib/modules
install -m 755 "$probe" test/probe
install -m 755 "$lab/image-check" test/etc/init.d/kahaf-image-check
ln -s ../init.d/kahaf-image-check test/etc/rc.d/S99kahaf-image-check
truncate -s 8M saved
boot() {
    rm -f root.img
    mksquashfs test root.img -comp xz -b 256k -noappend -quiet -no-progress
    # Space behind it for the overlay, as on a disk image of OpenWrt.
    truncate -s 256M root.img
    timeout 240s qemu-system-aarch64 -machine virt -cpu cortex-a53 -m 256M \
        -display none -serial stdio -monitor none -no-reboot -nic none \
        -drive file=root.img,format=raw,if=none,id=root -device virtio-blk-device,drive=root \
        -drive file=saved,format=raw,if=none,id=saved -device virtio-blk-device,drive=saved \
        -device virtio-rng-device -kernel kernel \
        -append "console=ttyAMA0 root=$3 rootfstype=squashfs ro rootwait kahaf_check=$1 panic=1" </dev/null >"$2" 2>&1 || true
}
# The order of the two disks depends on the machine. Ask once.
disk=/dev/vda
boot fresh fresh.log $disk
if ! grep -q KAHAF_IMAGE_START fresh.log; then disk=/dev/vdb; boot fresh fresh.log $disk; fi
grep -a 'KAHAF_IMAGE' fresh.log || { tail -120 fresh.log; exit 1; }
grep -aq '^KAHAF_IMAGE_PASS fresh' fresh.log || { tail -120 fresh.log; exit 1; }
grep -aq '^KAHAF_IMAGE_DRIVE' fresh.log
size=$(grep -a '^KAHAF_IMAGE_SAVED ' fresh.log | tr -d '\r' | cut -d' ' -f2)
head -c "$size" saved >test/sysupgrade.tgz
tar -tzf test/sysupgrade.tgz | grep -E '^etc/kahaf/|^etc/config/kahaf$|^etc/passwd$'
boot keep keep.log $disk
grep -a 'KAHAF_IMAGE' keep.log || { tail -120 keep.log; exit 1; }
grep -aq '^KAHAF_IMAGE_PASS keep' keep.log || { tail -120 keep.log; exit 1; }
for what in LEDGER VERIFIER KEY; do
    [[ $(grep -a "^KAHAF_IMAGE_$what " fresh.log) == "$(grep -a "^KAHAF_IMAGE_$what " keep.log)" ]]
done
echo "PASS the image starts, and starts with kept settings, owner account, records and certificate"
