#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
"${CC:-cc}" -std=c11 -O2 -Wall -Wextra -Werror -pedantic \
  backend/{billing,storage,registry}.c tests/policy/snapshot.c \
  "${SQLITE_LIB:--lsqlite3}" -o "$tmp/fixture"
"$tmp/fixture" "$tmp/lab.db" >"$tmp/records"
echo "PASS registry decisions, final grace day, expiry, payment and reopen"
if [[ ${1:-} == --records-only ]]; then cat "$tmp/records"; exit 0; fi
sudo unshare --net -- bash tests/policy/forward.sh "$tmp/records"
"${CC:-cc}" -std=c11 -O2 -Wall -Wextra -Werror -pedantic \
  backend/{billing,storage,registry}.c policy/{rates,shaping,leases,ownership6}.c tests/policy/shaping.c \
  "${SQLITE_LIB:--lsqlite3}" -o "$tmp/shape"
"$tmp/shape" "$tmp/shape.db" "$tmp/high" "$tmp/low" "$tmp/classifier" "$tmp/refreshed" "$tmp/replacement" >"$tmp/batch"
sudo unshare --net -- bash tests/policy/shape_net.sh "$tmp"
