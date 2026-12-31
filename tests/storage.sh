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
    backend/{billing,storage}.c tests/storage.c "${SQLITE_LIB:--lsqlite3}" -o "$tmp/test"
  "$tmp/test" "$tmp/$mode.db"
  "${CC:-cc}" -std=c11 -Wall -Wextra -Werror -pedantic "${flags[@]}" \
    backend/{billing,storage,registry}.c tests/registry.c "${SQLITE_LIB:--lsqlite3}" -o "$tmp/registry"
  "$tmp/registry" "$tmp/$mode-registry.db"
  "${CC:-cc}" -std=c11 -Wall -Wextra -Werror -pedantic "${flags[@]}" \
    backend/{billing,storage,registry,snapshot}.c policy/{payment_note,rates}.c \
    tests/snapshot.c "${SQLITE_LIB:--lsqlite3}" -o "$tmp/snapshot"
  "$tmp/snapshot" "$tmp/$mode-snapshots"
  "${CC:-cc}" -std=c11 -Wall -Wextra -Werror -pedantic "${flags[@]}" \
    backend/{billing,storage,registry,snapshot,impact}.c policy/{payment_note,rates}.c \
    tests/impact.c "${SQLITE_LIB:--lsqlite3}" -o "$tmp/impact"
  "$tmp/impact" "$tmp/$mode-impact"
  "${CC:-cc}" -std=c11 -Wall -Wextra -Werror -pedantic "${flags[@]}" \
    backend/{billing,storage,registry,snapshot}.c tests/rollback.c \
    "${SQLITE_LIB:--lsqlite3}" -o "$tmp/rollback"
  (cd "$tmp" && ./rollback)
  "${CC:-cc}" -std=c11 -Wall -Wextra -Werror -pedantic "${flags[@]}" \
    backend/{billing,storage,registry,snapshot}.c policy/{backups,guard}.c tests/backups.c \
    -Wl,--wrap=renameat2,--wrap=rename,--wrap=unlink,--wrap=rmdir \
    "${SQLITE_LIB:--lsqlite3}" -o "$tmp/backups"
  mkdir -m 700 "$tmp/$mode-backups"
  "$tmp/backups" "$tmp/$mode-backups"
  "${CC:-cc}" -std=c11 -Wall -Wextra -Werror -pedantic "${flags[@]}" \
    backend/{billing,storage,registry,snapshot}.c policy/{backups,guard,archive,clock}.c tests/archive.c \
    -Wl,--wrap=renameat2,--wrap=unlink,--wrap=rmdir,--wrap=mkdir,--wrap=fsync,--wrap=write,--wrap=statvfs,--wrap=mkdtemp \
    "${SQLITE_LIB:--lsqlite3}" -lcrypto -o "$tmp/archive"
  mkdir -m 700 "$tmp/$mode-archive"
  "$tmp/archive" "$tmp/$mode-archive"
  "${CC:-cc}" -std=c11 -Wall -Wextra -Werror -pedantic "${flags[@]}" \
    backend/{billing,storage,registry,snapshot,impact,admin}.c \
    policy/{records,backups,guard,collection,payment_note,rates}.c tests/records.c \
    -Wl,--wrap=renameat2,--wrap=unlink,--wrap=rmdir "${SQLITE_LIB:--lsqlite3}" -lcrypto -o "$tmp/records"
  mkdir -m 700 "$tmp/$mode-records"
  "$tmp/records" "$tmp/$mode-records"
done

# Exercise the same date and payment-method aggregation used by the HTTPS service.
"${CC:-cc}" -std=c11 -Wall -Wextra -Werror -pedantic -I. -O2 -ffunction-sections -fdata-sections -Wl,--gc-sections \
    tests/statement.c backend/{billing,storage,registry,admin}.c policy/{collection,payment_note,extra}.c \
    "${SQLITE_LIB:--lsqlite3}" -lcrypto -o "$tmp/statement"
"$tmp/statement" "$tmp/statement.db"
