#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
"${CC:-cc}" -std=c11 -Wall -Wextra -Werror -pedantic -O2 \
  backend/{billing,storage,registry}.c tests/host_fixture.c "${SQLITE_LIB:--lsqlite3}" -o "$tmp/create"
for mode in 0 1; do
  mkdir -m 700 "$tmp/$mode"
  "$tmp/create" "$tmp/$mode/billing.db"
  SANITIZE=$mode bash host/build.sh
  SANITIZE=$mode bash tests/enroll.sh
  python3 tests/identity.py "$PWD/native/kahaf-admin"
  PYTHONPATH=host python3 tests/interfaces.py
  SANITIZE=$mode PYTHONPATH=host python3 tests/native.py "$tmp/$mode"
  mkdir -m 700 "$tmp/bootstrap-$mode"
  SANITIZE=$mode PYTHONPATH=host python3 tests/bootstrap.py "$tmp/bootstrap-$mode"
  mkdir -m 700 "$tmp/service-$mode"
  python3 tests/service.py "$tmp/service-$mode" "$PWD/native/kahaf-admin"
done
sh tests/init.sh openwrt/kahaf-admin/files
