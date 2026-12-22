#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
node tests/policy/calendar.cjs >"$tmp/calendar"
if [[ $# == 2 ]]; then
    awk '$1=="RAW_METER" {print $2,$3,$4}' "$1" >"$tmp/meters"
    test "$(wc -l <"$tmp/meters")" -eq 4
    registry=$2
else
    "${CC:-cc}" -std=c11 -Wall -Wextra -Werror -O2 backend/{billing,storage,registry}.c \
        tests/policy/snapshot.c "${SQLITE_LIB:--lsqlite3}" -o "$tmp/fixture"
    registry="$tmp/fixture.db"
    "$tmp/fixture" "$registry" >/dev/null
    printf '3 0 0\n6 0 0\n3 276 476\n6 676 876\n' >"$tmp/meters"
fi
for mode in release sanitized; do
    flags=(-O2)
    if [[ $mode == sanitized ]]; then
        flags=(-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -no-pie)
    fi
    "${CC:-cc}" -std=c11 -Wall -Wextra -Werror -pedantic "${flags[@]}" \
        policy/{usage,rollup}.c tests/policy/rollup.c "${SQLITE_LIB:--lsqlite3}" -o "$tmp/test"
    "$tmp/test" "$tmp/$mode.db"
    "${CC:-cc}" -std=c11 -Wall -Wextra -Werror -pedantic "${flags[@]}" \
        backend/{billing,storage,registry}.c policy/{usage,rollup,collector,scheduler,report,pages}.c tests/policy/collector.c \
        "${SQLITE_LIB:--lsqlite3}" -o "$tmp/collector"
    TZ=UTC "$tmp/collector" "$tmp/$mode-registry.db" "$tmp/$mode-source.db"
    "${CC:-cc}" -std=c11 -Wall -Wextra -Werror -pedantic "${flags[@]}" \
        backend/{billing,storage,registry}.c policy/{usage,rollup,collector,scheduler}.c \
        tests/policy/scheduler.c "${SQLITE_LIB:--lsqlite3}" -o "$tmp/scheduler"
    TZ=UTC "$tmp/scheduler" "$tmp/$mode-schedule-registry.db" "$tmp/$mode-schedule.db"
    "${CC:-cc}" -std=c11 -Wall -Wextra -Werror -pedantic "${flags[@]}" \
        backend/{billing,storage,registry,snapshot,impact}.c policy/{pair,history,usage,rollup,collector,scheduler,usage_store}.c \
        -DPAIR_OFFLINE_LAB tests/policy/history.c tests/policy/rehearsal.c tests/policy/stage_loss.c -Wl,--wrap=renameat2 "${SQLITE_LIB:--lsqlite3}" -o "$tmp/history"
    TZ=UTC "$tmp/history" "$tmp/$mode-history"
    "${CC:-cc}" -std=c11 -Wall -Wextra -Werror -pedantic "${flags[@]}" \
        backend/{billing,storage,registry}.c policy/{usage,rollup,collector,scheduler}.c \
        tests/policy/retirement.c "${SQLITE_LIB:--lsqlite3}" -o "$tmp/retirement"
    TZ=UTC "$tmp/retirement" "$tmp/$mode-retire-registry.db" "$tmp/$mode-retire.db"
    "${CC:-cc}" -std=c11 -Wall -Wextra -Werror -pedantic "${flags[@]}" \
        policy/{usage,rollup,collector,scheduler,report}.c tests/policy/report.c \
        "${SQLITE_LIB:--lsqlite3}" -o "$tmp/report"
    TZ=America/New_York "$tmp/report" "$tmp/$mode-retire.db" "$tmp/$mode-reports.db" <"$tmp/calendar"
    "${CC:-cc}" -std=c11 -Wall -Wextra -Werror -pedantic "${flags[@]}" \
        policy/{usage,rollup,collector,scheduler,report,pages}.c tests/policy/pages.c \
        "${SQLITE_LIB:--lsqlite3}" -o "$tmp/pages"
    "$tmp/pages" "$tmp/$mode-retire.db" "$tmp/$mode-pages.db"
    "${CC:-cc}" -std=c11 -Wall -Wextra -Werror -pedantic "${flags[@]}" \
        policy/{usage,rollup,collector,scheduler,usage_store,ingest,report,pages}.c \
        tests/policy/ingest.c "${SQLITE_LIB:--lsqlite3}" -o "$tmp/ingest"
    "$tmp/ingest" "$registry" "$tmp/$mode-ingest.db" <"$tmp/meters"
    if [[ $# -ge 1 ]]; then
        awk '$1=="USAGE" {print $2,$3,$4}' "$1" | "$tmp/test" "$tmp/$mode-guest.db" guest
    fi
    if [[ $# == 2 ]]; then
        awk '$1=="USAGE" {print $2,$3,$4}' "$1" | "$tmp/collector" "$2" "$tmp/$mode-mapped.db" guest
    fi
done
