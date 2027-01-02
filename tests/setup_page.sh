#!/usr/bin/env bash
# The root helper of the LuCI setup page with the real certificate, enrollment
# and store programs, in an empty network namespace. Needs root for that.
set -euo pipefail
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
chmod 755 "$tmp"
bash openwrt/stage.sh "$tmp/pkg"
src="$tmp/pkg/src"
mkdir "$tmp/programs"
flags=(-std=c11 -Wall -Wextra -Werror -pedantic)
place=(-DHOME_DIR="\"$tmp/private\"" -DADMIN="\"$tmp/programs/admin\"")
"${CC:-cc}" "${flags[@]}" -O2 "$src"/backend/*.c "$src"/native/*.c "${SQLITE_LIB:--lsqlite3}" -lcrypto -o "$tmp/programs/admin" &
"${CC:-cc}" "${flags[@]}" -O2 -DPANEL_LIBRARY "${place[@]}" -DTLS_DIR="\"$tmp/private/tls/\"" -DREMOTE_TLS_DIR="\"$tmp/private/remote/tls/\"" -DLOOK="\"$src/look\"" -DASSETS="\"$src/panel/\"" -DAUTHORITY_FILE="\"$tmp/private/ca/server.crt\"" \
    "$src"/panel/*.c -lssl -lcrypto -o "$tmp/programs/httpsd" &
"${CC:-cc}" "${flags[@]}" -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -no-pie "${place[@]}" \
    -DACCOUNT='"nobody"' -DPROGRAMS="\"$tmp/programs/\"" -DSERVICES="\"$tmp/services/\"" \
    -DWINDOW_FILE="\"$tmp/window\"" -DTUNNEL='"tunnel"' -DTUNNEL_DIR="\"$tmp/tunnel\"" -DSESSION_EDITS="\"$tmp/edits-\"" -DUCI="\"$tmp/uci\"" -DUHTTPD="\"$tmp/uhttpd\"" -DSHADOW_FILE="\"$tmp/shadow\"" -DHOUR=1 -DRENEWAL_FILE="\"$tmp/renewal\"" -DCLOCK_MARK="\"$tmp/clock\"" -Wl,--wrap=adjtimex \
    "$src"/setup/main.c "$src"/control/tool.c tests/portal/clock.c -lcrypto -o "$tmp/setup" &
for job in $(jobs -p); do wait "$job"; done
run=(unshare --net -- env PYTHONDONTWRITEBYTECODE=1 "$(command -v python3)" tests/setup_page.py "$tmp" "$(id -u):$(id -g)" "$(readlink /proc/self/ns/net)")
if [[ $(id -u) != 0 ]]; then run=(sudo "${run[@]}"); fi
"${run[@]}"
run=(unshare --net -- env PYTHONDONTWRITEBYTECODE=1 "$(command -v python3)" tests/authority_browser.py "$tmp" "$tmp/programs/admin" "$(readlink /proc/self/ns/net)")
if [[ $(id -u) != 0 ]]; then run=(sudo "${run[@]}"); fi
"${run[@]}"
if [[ $(id -u) != 0 ]]; then sudo chown -R "$(id -u):$(id -g)" "$tmp"; fi
