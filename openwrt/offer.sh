#!/usr/bin/env bash
# Puts one checked package into a folder that LuCI can install from: the signed
# package, an archive with the public key and the checksums. Publishes nothing.
# Usage: offer.sh PACKAGE APK_PROGRAM NEW_FOLDER
set -euo pipefail
umask 077
package=$1 apk=$2 out=$3
name=$(basename "$package" .apk)
[[ "$name" =~ ^kahaf-admin-[0-9]+\.[0-9]+\.[0-9]+-r[0-9]+$ ]]
mkdir "$out"
keep=$(mktemp -d)
trap 'rm -rf "$keep"' EXIT
# One key pair for this one package. The private half ends with this script, so
# the key on a router can never approve anything else.
openssl ecparam -name prime256v1 -genkey -noout -out "$keep/private.pem"
mkdir -p "$keep/root/etc/apk/keys" "$keep/none"
key="etc/apk/keys/$name.pem"
openssl ec -in "$keep/private.pem" -pubout -out "$keep/root/$key" 2>/dev/null
chmod 644 "$keep/root/$key"
cp "$package" "$out/$name.apk"
"$apk" adbsign --allow-untrusted --sign-key "$keep/private.pem" "$out/$name.apk"
rm "$keep/private.pem"
"$apk" verify --keys-dir "$keep/root/etc/apk/keys" "$out/$name.apk"
# The router's own check: refused without the key, and after a changed byte.
if "$apk" verify --keys-dir "$keep/none" "$out/$name.apk" >/dev/null 2>&1; then
    echo 'Accepted without the key' >&2
    exit 1
fi
cp "$out/$name.apk" "$keep/changed.apk"
size=$(stat -c %s "$keep/changed.apk")
byte=$(od -An -tu1 -j $((size / 2)) -N 1 "$keep/changed.apk" | tr -d ' ')
printf "\\x$(printf %02x $((byte ^ 1)))" | dd of="$keep/changed.apk" bs=1 seek=$((size / 2)) conv=notrunc status=none
if "$apk" verify --keys-dir "$keep/root/etc/apk/keys" "$keep/changed.apk" >/dev/null 2>&1; then
    echo 'Accepted a changed package' >&2
    exit 1
fi
# Only this file. Restoring it in LuCI changes no setting.
tar -C "$keep/root" --owner=0 --group=0 --numeric-owner -czf "$out/$name-key.tar.gz" "$key"
[[ $(tar -tzf "$out/$name-key.tar.gz") == "$key" ]]
cat >"$out/README.txt" <<EOF
$name for OpenWrt 25.12.6 on mediatek/filogic (aarch64_cortex-a53).

This is a package for a test router, not a firmware image. It has not been
tested on real hardware. Never upload any of these files under "Flash image".
Do not use it on a router that customers or a household depend on.
The order of the test is in docs/BENCH.md of the repository.

1. System > Backup / Flash Firmware > Restore: $name-key.tar.gz
   The router restarts. No setting changes.
2. System > Software: Update lists, then Upload Package: $name.apk
3. Services > Kahaf OS. Every switch is off at first.
EOF
(cd "$out"; sha256sum "$name.apk" "$name-key.tar.gz" README.txt >SHA256SUMS)
if grep -rlq 'PRIVATE KEY' "$out"; then exit 1; fi
chmod 755 "$out"
chmod 644 "$out"/*
ls -l "$out"
echo "PASS signed package with a key of its own, refused without it and after a change"
