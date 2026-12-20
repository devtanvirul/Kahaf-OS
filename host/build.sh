#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
"${CC:-cc}" -std=c11 -O2 -fPIC -shared -Wall -Wextra -Werror -pedantic \
  backend/{billing,storage,registry,admin}.c host/bridge.c \
  "${SQLITE_LIB:--lsqlite3}" -lcrypto -o host/kahaf.so
