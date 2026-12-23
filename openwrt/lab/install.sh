#!/usr/bin/env bash
# Run only from the matching armsr SDK. No existing package payload is staged.
set -euo pipefail
lab=$(cd "$(dirname "$0")" && pwd)
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
export STAGING_DIR=$PWD/staging_dir
cc=$(find staging_dir/toolchain-*/bin -name 'aarch64*-gcc' | head -1)
mkdir -p "$tmp/extra/feed"
"$cc" -Os "$lab/probe.c" -o "$tmp/extra/probe"
cp "$1"/*.apk "$tmp/extra/feed/"
apk=$PWD/staging_dir/host/bin/apk
# Sign only this disposable feed. Never put the signing key in the VM.
mkdir "$tmp/extra/lab-keys"
openssl ecparam -name prime256v1 -genkey -noout -out "$tmp/lab-key.pem"
openssl ec -in "$tmp/lab-key.pem" -pubout >"$tmp/extra/lab-keys/lab-key.pem.pub"
cd "$tmp"
install -m 755 "$lab/install-init" extra/kahaf-install
openssl rand -hex 24 | tr -d '\n' >extra/lab-password
for mode in fresh upgrade; do
    openssl rand -hex 16 | tr -d '\n' >"extra/lab-code-$mode"
done
chmod 600 extra/lab-password extra/lab-code-*
url=https://downloads.openwrt.org/releases/25.12.6/targets/armsr/armv8/openwrt-25.12.6-armsr-armv8
for f in generic-kernel.bin rootfs.cpio.gz; do
    curl -fsSL --retry 3 --max-time 120 "$url-$f" -o "$f"
done
echo '2b9ce48df5536e993ee691339057828488e4a31be9c2bb5d3f6120f1135fcbb0  generic-kernel.bin
3b2650b0ec84980258a28e45c869d7915d7dc33c2b66d850a01f2b1edc761379  rootfs.cpio.gz' | sha256sum -c -
gzip -dc rootfs.cpio.gz >ramdisk
# Two optional packages of this release for fair sharing, with what they need.
# apk checks them with the keys inside the pinned image.
mkdir image official
(cd image; cpio -id --quiet --no-absolute-filenames <../ramdisk 2>/dev/null || true; ls etc/apk/keys)
# The setup page is tested in the LuCI that comes with this image.
ls image/usr/share/luci/menu.d image/www/luci-static/resources/form.js image/sbin/rpcd
# What its pages do with an uploaded package and an uploaded backup.
grep -n 'backup' image/www/luci-static/resources/view/system/flash.js || true
grep -n -A4 'CONF_RESTORE' image/sbin/sysupgrade || true
grep -n 'upload\|untrusted' image/www/luci-static/resources/view/package-manager.js
release=https://downloads.openwrt.org/releases/25.12.6
curl -fsSL --retry 3 --max-time 60 "$release/targets/armsr/armv8/profiles.json" -o profiles.json
echo '7bde6bd0c4255c17cd9628d407a2d0bd2a5e3000d131bba0b5f46faaa646a733  profiles.json' | sha256sum -c -
kmods=$(jq -r '.linux_kernel|"\(.version)-\(.release)-\(.vermagic)"' profiles.json)
"$apk" fetch --no-cache --arch aarch64_generic --keys-dir "$tmp/image/etc/apk/keys" --repositories-file /dev/null \
    --repository "$release/targets/armsr/armv8/kmods/$kmods/packages.adb" \
    --repository "$release/targets/armsr/armv8/packages/packages.adb" \
    --repository "$release/packages/aarch64_generic/base/packages.adb" \
    --recursive --output official tc-tiny kmod-sched-core
ls -l official
# What the image has stays as it is.
rm -f official/{kernel,libc,libgcc1,busybox,base-files}-*.apk
cp official/*.apk extra/feed/
(cd extra/feed; sha256sum *.apk
 "$apk" mkndx --allow-untrusted --sign "$tmp/lab-key.pem" --output packages.adb *.apk)
mkdir extra/signed
mkdir -p key/etc/apk/keys
install -m 644 extra/lab-keys/lab-key.pem.pub key/etc/apk/keys/kahaf-lab.pem
tar -C key --owner=0 --group=0 --numeric-owner -czf extra/signed/key.tar.gz etc/apk/keys/kahaf-lab.pem
cp extra/feed/kahaf-admin-0.32.1-r1.apk extra/signed/upload.apk
"$apk" adbsign --allow-untrusted --sign-key "$tmp/lab-key.pem" extra/signed/upload.apk
(cd extra; find . -print0 | cpio --null -o --format=newc --owner=0:0) >>ramdisk
for mode in fresh upgrade; do
    sudo unshare --net -- bash "$lab/network.sh" timeout 540s "$(command -v python3)" -u \
        "$lab/browser.py" --installed qemu-system-aarch64 -machine virt -cpu cortex-a53 -m 256M \
        -display none -serial stdio -monitor none -no-reboot \
        -netdev tap,id=n1,ifname=tap1,script=no,downscript=no -device virtio-net-pci,netdev=n1,romfile=,mac=52:54:00:00:00:01 \
        -netdev tap,id=n2,ifname=tap2,script=no,downscript=no -device virtio-net-pci,netdev=n2,romfile=,mac=52:54:00:00:00:02 \
        -device virtio-rng-device -kernel generic-kernel.bin -initrd ramdisk \
        -append "console=ttyAMA0 rdinit=/kahaf-install kahaf_install=$mode panic=1 quiet" || {
        tail -100 console
        exit 1
    }
    tail -75 console
    if [[ "$mode" == fresh ]]; then grep '^WIFI-TOOL' console || echo 'The guest image has no wifi command'; fi
    # One command per marker: set -e ignores a failure inside an && list.
    if [[ "$mode" == fresh ]]; then
        for marker in DATA_DISCARD CONTROL TRAFFIC LINE POLICY BILLING SETUP UPLOAD_SIGNED; do grep "^KAHAF_${marker}_PASS" console; done
        grep '^KAHAF_UPLOAD_UNSIGNED_DENIED' console
    fi
    [[ $(grep -c '^KAHAF_REMOTE_OFF_PASS' console) == 3 ]]
    grep -q '^KAHAF_ENROLLMENT_PASS' console
    grep -q '^KAHAF_IDENTITY_PASS' console
    if [[ "$mode" == upgrade ]]; then grep -q '^KAHAF_UPGRADE_PASS' console; fi
    grep -q "^KAHAF_INSTALL_PASS $mode" console
done
