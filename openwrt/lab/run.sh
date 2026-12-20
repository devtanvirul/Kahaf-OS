#!/usr/bin/env bash
# Invoked by the SDK check with disposable inputs only. No external network or disks.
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
mkdir -m 700 extra/etc/kahaf/tls
openssl req -x509 -newkey ec -pkeyopt ec_paramgen_curve:P-256 -nodes -days 1 \
    -subj /CN=kahaf-lab -addext 'subjectAltName=IP:10.23.1.1' \
    -keyout extra/etc/kahaf/tls/server.key -out extra/etc/kahaf/tls/server.crt
chmod 600 extra/etc/kahaf/tls/server.key
cp -a "$state" extra/etc/kahaf/state
install -m 600 "$state/../lab-password" extra/lab-password
install -m 600 "$lab/panel.sh" extra/panel.sh
# Replace only the guest copy with a populated synthetic database.
repo=$(cd "$lab/../.." && pwd)
cc -std=c11 -O2 "$repo"/backend/{billing,storage,registry}.c "$repo/tests/host_fixture.c" -lsqlite3 -o fixture
./fixture "$tmp/test.db"
install -m 600 test.db extra/etc/kahaf/state/billing.db
cp "$libs"/lib/lib{ssl.so.3,crypto.so.3,sqlite3.so.0,z.so.1} extra/usr/lib/
install -m 755 "$lab/init" extra/kahaf-lab
install -m 755 probe extra/probe
gzip -dc rootfs.cpio.gz > ramdisk
(cd extra; find . -print0 | cpio --null -o --format=newc --owner=0:0) >>ramdisk
sudo unshare --net -- bash "$lab/network.sh" timeout 190s "$(command -v python3)" -u "$lab/browser.py" \
    qemu-system-aarch64 -machine virt -cpu cortex-a53 -m 512M \
    -display none -serial stdio -monitor none -no-reboot \
    -netdev tap,id=n1,ifname=tap1,script=no,downscript=no -device virtio-net-pci,netdev=n1,romfile=,mac=52:54:00:00:00:01 \
    -netdev tap,id=n2,ifname=tap2,script=no,downscript=no -device virtio-net-pci,netdev=n2,romfile=,mac=52:54:00:00:00:02 \
    -device virtio-rng-device -kernel generic-kernel.bin -initrd ramdisk \
    -append 'console=ttyAMA0 rdinit=/kahaf-lab kahaf_lab=1 panic=1 quiet' || {
    tail -100 console
    exit 1
}
tail -65 console
grep -q '^KAHAF_AUTO_RESPAWN ' console
[[ $(grep -c '^KAHAF_PANEL_READS ' console) == 2 ]]
grep -q '^KAHAF_PANEL_RECOVERY_PASS' console
grep -q '^KAHAF_LAB_PASS' console
