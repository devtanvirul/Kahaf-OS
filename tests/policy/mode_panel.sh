#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
root=$(mktemp -d)
trap 'rm -rf "$root"' EXIT
umask 077
mkdir "$root/state" "$root/run"
openssl req -x509 -newkey ec -pkeyopt ec_paramgen_curve:P-256 -nodes -days 1 \
    -subj /CN=lab -addext 'subjectAltName=IP:127.0.0.1' \
    -keyout "$root/server.key" -out "$root/server.crt"
flags=(-std=c11 -Wall -Wextra -Werror -pedantic -O2)
"${CC:-cc}" "${flags[@]}" backend/{billing,storage,registry,admin}.c native/{credentials,service}.c \
    policy/{mode_control,mode_service}.c tests/policy/mode_socket.c "${SQLITE_LIB:--lsqlite3}" -lcrypto -o "$root/worker"
"${CC:-cc}" "${flags[@]}" -Inative -DPANEL_LIBRARY -DPANEL_REPORT_LAB -DPANEL_MODE_LAB \
    -DRUNTIME="\"$root/run\"" -DTLS_DIR="\"$root/\"" -DASSETS="\"$root/\"" \
    native/panel/{adapter,https,enroll}.c native/management.c -lssl -lcrypto -o "$root/panel"
cp host/mode.html "$root/index.html"
cp host/mode.js "$root/app.js"
cp host/mode.css "$root/style.css"
python3 tests/policy/mode_panel.py "$root"
