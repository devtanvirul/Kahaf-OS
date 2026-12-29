#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
bash host/build.sh
"${CC:-cc}" -std=c11 -Wall -Wextra -Werror -pedantic -O2 \
  backend/{billing,storage,registry}.c tests/host_fixture.c "${SQLITE_LIB:--lsqlite3}" -o "$tmp/create"
"$tmp/create" "$tmp/billing.db"
openssl req -x509 -newkey rsa:2048 -nodes -days 1 -subj /CN=127.0.0.1 \
  -addext 'subjectAltName=IP:127.0.0.1' -keyout "$tmp/server.key" -out "$tmp/server.crt" 2>/dev/null
PYTHONPATH=host python3 tests/https_test.py "$tmp"
mkdir -m 700 "$tmp/first"
cp "$tmp/server.key" "$tmp/server.crt" "$tmp/first/"
PYTHONPATH=host python3 tests/setup_https.py "$tmp/first"
mkdir -m 700 "$tmp/panel" "$tmp/panel/state"
cp "$tmp/server.key" "$tmp/server.crt" "$tmp/panel/"
"$tmp/create" "$tmp/panel/state/billing.db" --directory
PYTHONPATH=host python3 tests/panel.py "$tmp/panel"
mkdir -m 700 "$tmp/cgi" "$tmp/cgi/state"
cp "$tmp/server.key" "$tmp/server.crt" "$tmp/cgi/"
"$tmp/create" "$tmp/cgi/state/billing.db" --directory
bash openwrt/stage.sh "$tmp/cgi/package"
"${CC:-cc}" -std=c11 -Wall -Wextra -Werror -pedantic -Os \
  -DRUNTIME="\"$tmp/cgi/run\"" "$tmp/cgi/package/src/panel/adapter.c" -o "$tmp/cgi/panel.cgi"
PYTHONPATH=host python3 tests/panel.py "$tmp/cgi" native
bash tests/policy/report_service.sh --browser
"${CC:-cc}" -std=c11 -Wall -Wextra -Werror -pedantic -O2 \
  backend/{billing,storage,registry}.c policy/{leases,portal,portal_page,portal_settings,payment_note,payqr,claims,words}.c \
  tests/policy/portal.c "${SQLITE_LIB:--lsqlite3}" -o "$tmp/portal"
"$tmp/portal" "$tmp/portal.db" "$tmp/grace.html" "$tmp/expired.html"
python3 tests/policy/portal_browser.py "$tmp"
