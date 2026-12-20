#!/usr/bin/env bash
# Inspect release inputs without running target code or touching an installed system.
set -euo pipefail
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cd "$tmp"
url=https://downloads.openwrt.org/releases/25.12.6/targets/armsr/armv8
curl -fsSL --retry 3 "$url/openwrt-25.12.6-armsr-armv8-rootfs.cpio.gz" -o root.gz
echo '3b2650b0ec84980258a28e45c869d7915d7dc33c2b66d850a01f2b1edc761379  root.gz' | sha256sum -c -
gzip -dc root.gz | cpio -id --no-absolute-filenames --no-preserve-owner 'etc/*' 'lib/apk/*' 'usr/lib/apk/*' 'sbin/apk' 'usr/bin/apk'
cat etc/openwrt_release
ls -l etc/apk lib/apk/db
cat etc/apk/arch etc/apk/world
grep -E '^(P:|A:)' lib/apk/db/installed | sort -u
curl -fsSL --retry 3 "$url/sha256sums" | grep -E 'sdk-|profiles.json|feeds.buildinfo'
