#!/usr/bin/env bash
# Copies of the whole setup for Google Drive, and the way back: the program of
# the package, a router folder made up here, and the owner's script in a server
# that answers like Google. Nothing leaves this machine. Needs root for an empty
# network namespace.
set -euo pipefail
cd "$(dirname "$0")/.."
node tests/drive_google.cjs
node tests/luci_drive.cjs
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
chmod 755 "$tmp"
# On the router /var is a link to /tmp.
ln -s . "$tmp/var"
bash openwrt/stage.sh "$tmp/pkg"
src="$tmp/pkg/src"
"${CC:-cc}" -std=c11 -Wall -Wextra -Werror -pedantic -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -no-pie \
    -DKAHAF_VERSION='"0.71.1"' -DROOT="\"$tmp/root\"" -DRUN_DIR="\"$tmp/var/run\"" -DDRIVE_STATE_FILE="\"$tmp/run/state\"" -DACCOUNT='"nobody"' \
    -DSYSUPGRADE="\"$tmp/tools/sysupgrade\"" -DTAR="\"$tmp/tools/tar\"" -DREBOOT="\"$tmp/tools/reboot\"" -DSERVICE="\"$tmp/tools/service\"" \
    -DBOARD_FILE="\"$tmp/board\"" -DTICK=1 -DREST_FIRST=6 -DREST_SOON=1 -DCLOCK_MARK="\"$tmp/clock\"" -Wl,--wrap=adjtimex \
    -DDRIVE_HOST='"script.test"' -DDRIVE_ANSWERS='"answers.test"' -DDRIVE_PORT='"8445"' -DDRIVE_ROOTS="\"$tmp/roots.crt\"" \
    "$src"/drive/*.c "$src"/bot/json.c "$src"/control/tool.c "$src"/policy/drive_state.c tests/portal/clock.c "${SQLITE_LIB:--lsqlite3}" -lssl -lcrypto -o "$tmp/drive"
mkdir "$tmp/google" "$tmp/google/drive"
for name in google strange; do
    openssl req -x509 -newkey ec -pkeyopt ec_paramgen_curve:P-256 -nodes -days 2 -subj /CN=test \
        -addext subjectAltName=DNS:script.test,DNS:answers.test -keyout "$tmp/google/$name.key" -out "$tmp/google/$name.crt" 2>/dev/null
done
cp "$tmp/google/google.crt" "$tmp/roots.crt"
chmod 644 "$tmp/roots.crt"
printf '127.0.0.1 script.test answers.test\n' >"$tmp/hosts"
run=(unshare --net --mount -- env PYTHONDONTWRITEBYTECODE=1 "$(command -v python3)" tests/drive.py "$tmp" "$(command -v node)" "$(id -u):$(id -g)" "$(readlink /proc/self/ns/net)")
if [[ $(id -u) != 0 ]]; then run=(sudo "${run[@]}"); fi
"${run[@]}"
