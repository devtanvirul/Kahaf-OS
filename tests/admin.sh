#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
for mode in release sanitized; do
  flags=(-O2)
  if [[ $mode == sanitized ]]; then
    flags=(-O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -no-pie)
  fi
  "${CC:-cc}" -std=c11 -Wall -Wextra -Werror -pedantic "${flags[@]}" \
    backend/{billing,storage,registry,admin}.c policy/mode_control.c tests/policy/mode_control.c \
    "${SQLITE_LIB:--lsqlite3}" -lcrypto -o "$tmp/mode-control"
  "$tmp/mode-control" "$tmp/$mode-control"
  "${CC:-cc}" -std=c11 -Wall -Wextra -Werror -pedantic "${flags[@]}" \
    backend/{billing,storage,registry,admin}.c native/{credentials,service}.c \
    policy/{mode_control,mode_service}.c tests/policy/mode_socket.c \
    "${SQLITE_LIB:--lsqlite3}" -lcrypto -o "$tmp/mode-socket"
  python3 -I tests/policy/mode_socket.py "$tmp/mode-socket"
  "${CC:-cc}" -std=c11 -Wall -Wextra -Werror -pedantic "${flags[@]}" \
    backend/{billing,storage,registry,admin}.c tests/admin.c "${SQLITE_LIB:--lsqlite3}" -lcrypto -o "$tmp/admincheck"
  "$tmp/admincheck" "$tmp/$mode-admincheck.db"
  mkdir "$tmp/$mode-status"
  "${CC:-cc}" -std=c11 -Wall -Wextra -Werror -pedantic "${flags[@]}" -ftrivial-auto-var-init=pattern \
    -DSTATUS_ROOT="\"$tmp/$mode-status/\"" backend/{billing,storage,registry,admin}.c native/status.c tests/status.c \
    "${SQLITE_LIB:--lsqlite3}" -lcrypto -o "$tmp/status"
  "$tmp/status" "$tmp/$mode-status"
  "${CC:-cc}" -std=c11 -Wall -Wextra -Werror -pedantic "${flags[@]}" \
    backend/{billing,storage,registry,admin}.c policy/{payment,payment_note}.c tests/policy/payment.c \
    "${SQLITE_LIB:--lsqlite3}" -lcrypto -o "$tmp/payment"
  "$tmp/payment" "$tmp/$mode-payment.db"
  "${CC:-cc}" -std=c11 -Wall -Wextra -Werror -pedantic "${flags[@]}" \
    backend/{billing,storage,registry,admin}.c policy/{collection,payment_note}.c tests/policy/collection.c \
    "${SQLITE_LIB:--lsqlite3}" -lcrypto -o "$tmp/collection"
  "$tmp/collection" "$tmp/$mode-collection.db"
  "${CC:-cc}" -std=c11 -Wall -Wextra -Werror -pedantic "${flags[@]}" \
    backend/{billing,storage,registry,admin}.c policy/{customer_review,rates,payment_note}.c \
    tests/policy/customer_review.c "${SQLITE_LIB:--lsqlite3}" -lcrypto -o "$tmp/customer"
  "$tmp/customer" "$tmp/$mode-customer.db"
  "${CC:-cc}" -std=c11 -Wall -Wextra -Werror -pedantic "${flags[@]}" \
    backend/{billing,storage,registry}.c policy/{leases,portal,portal_page,portal_settings,payment_note,payqr,claims,words}.c \
    tests/policy/portal.c "${SQLITE_LIB:--lsqlite3}" -o "$tmp/portal"
  "$tmp/portal" "$tmp/$mode-portal.db" "$tmp/$mode-grace.html" "$tmp/$mode-expired.html"
done
"${CC:-cc}" -std=c11 -Wall -Wextra -Werror -pedantic -D_POSIX_C_SOURCE=200809L "${flags[@]}" \
  backend/{billing,storage,registry}.c policy/{leases,portal,portal_page,portal_settings,payment_note,payqr,claims,words}.c \
  tests/portal_texts.c "${SQLITE_LIB:--lsqlite3}" -o "$tmp/texts"
node tests/portal_texts.cjs "$tmp/texts"
