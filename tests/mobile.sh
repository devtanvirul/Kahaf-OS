#!/usr/bin/env bash
# The Android app without a phone: the Rust tests, and what must never be in
# the sources or in the APK.
#   mobile.sh [APK]     also looks into a finished APK, needs ANDROID_HOME
set -euo pipefail
cd "$(dirname "$0")/.."
(cd mobile/core && cargo clippy --quiet --locked --all-targets -- -D warnings && cargo test --quiet --locked)
apk=${1:-}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

# Everything about a router is typed on the phone. Made-up addresses and codes
# are in tests only, which end each Rust file.
mkdir "$tmp/sources"
while IFS= read -r -d '' file; do
    mkdir -p "$tmp/sources/$(dirname "$file")"
    sed '/^#\[cfg(test)\]/,$d' "$file" >"$tmp/sources/$file"
done < <(find mobile \( -name target -o -name build \) -prune -o -type f ! -name Cargo.lock -print0)
secret='-----BEGIN|\b(10|127|172\.(1[6-9]|2[0-9]|3[01])|192\.168)(\.[0-9]{1,3}){2,3}\b|\b([0-9A-Fa-f]{2}:){5,}[0-9A-Fa-f]{2}\b|\b[0-9a-fA-F]{40,}\b'
if grep -rnP -- "$secret" "$tmp/sources" | grep -vE 'https://192\.168\.1\.1:8443/"\.$'; then
    echo "An address, a code or a key in the sources of the app" >&2
    exit 1
fi
if find mobile \( -name target -o -name build \) -prune -o -type f -print | grep -iE '\.(jks|keystore|p12|pfx|pem|key|apk)$'; then
    echo "A signing key or a finished APK among the sources" >&2
    exit 1
fi
if grep -rnE 'addJavascriptInterface|setWebContentsDebuggingEnabled|MODE_WORLD|Log\.[a-z]\(|setAllowUniversalAccess|MIXED_CONTENT_ALWAYS' mobile/app/java; then
    echo "Something that opens the app to pages, to other apps or to the log" >&2
    exit 1
fi
echo "PASS Rust tests, and no address, code, key or open door in the sources"

[[ $apk ]] || exit 0
tools=$(ls -d "${ANDROID_HOME:?}"/build-tools/* | sort -V | tail -1)
"$tools/apksigner" verify --min-sdk-version 29 "$apk"
"$tools/zipalign" -c -P 16 4 "$apk"
"$tools/aapt2" dump xmltree --file AndroidManifest.xml "$apk" >"$tmp/manifest"
"$tools/aapt2" dump permissions "$apk" | sed -n "s/^uses-permission: name='android.permission.\(.*\)'$/\1/p" | sort | tr '\n' ' ' >"$tmp/permissions"
want='ACCESS_NETWORK_STATE INTERNET POST_NOTIFICATIONS RECEIVE_BOOT_COMPLETED USE_BIOMETRIC '
[[ $(cat "$tmp/permissions") == "$want" ]] || { echo "Permissions: $(cat "$tmp/permissions")" >&2; exit 1; }
# Only the window with the icon may be started by others.
[[ $(grep -c 'android:exported.*=true' "$tmp/manifest") == 1 ]]
! grep -qE 'android:(debuggable|testOnly|allowBackup|usesCleartextTraffic).*=true' "$tmp/manifest"
mkdir "$tmp/apk"
unzip -q "$apk" -d "$tmp/apk"
for file in $(find "$tmp/apk" -type f); do strings -a "$file"; done >"$tmp/strings"
if grep -nP -- '-----BEGIN [A-Z ]*PRIVATE KEY|\b(10|192\.168)(\.[0-9]{1,3}){2,3}\b|/home/|/root/|\b([0-9A-F]{2}:){5,}' "$tmp/strings"; then
    echo "An address, a code, a key or a path of the build computer in the APK" >&2
    exit 1
fi
[[ $(stat -c %s "$apk") -lt 6000000 ]]
echo "PASS APK: signed, aligned for pages of 16 KB, five permissions, one open window, no address, key or path"
