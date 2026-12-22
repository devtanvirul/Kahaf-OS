#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
flags=(-O2)
if [[ ${SANITIZE:-0} == 1 ]]; then
  flags=(-O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -no-pie)
fi
"${CC:-cc}" -std=c11 "${flags[@]}" -Wall -Wextra -Werror -pedantic \
  backend/{billing,storage,registry,admin}.c native/{credentials,bootstrap,identity,service,status,worker}.c \
  "${SQLITE_LIB:--lsqlite3}" -lcrypto -o native/kahaf-admin
"${CC:-cc}" -std=c11 -O2 -Wall -Wextra -Werror -pedantic -fPIC -shared \
  native/management.c -o host/libmanagement.so
