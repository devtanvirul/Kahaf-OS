#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
for mode in release sanitized; do
    if [[ ${1:-} == --browser && $mode == sanitized ]]; then break; fi
    flags=(-O2)
    if [[ $mode == sanitized ]]; then
        flags=(-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -no-pie)
    fi
    common=(-std=c11 -Wall -Wextra -Werror -pedantic "${flags[@]}"
            backend/{billing,storage,registry,admin}.c native/credentials.c
            policy/{usage,rollup,collector,scheduler,report,pages,report_service}.c)
    "${CC:-cc}" "${common[@]}" tests/policy/report_service.c "${SQLITE_LIB:--lsqlite3}" -lcrypto -o "$tmp/check"
    "${CC:-cc}" "${common[@]}" native/service.c policy/report_worker.c "${SQLITE_LIB:--lsqlite3}" -lcrypto -o "$tmp/worker"
    mkdir -m 700 "$tmp/$mode" "$tmp/$mode/state" "$tmp/$mode/run"
    PYTHONPATH=host python3 tests/policy/report_service.py "$tmp/$mode" "$tmp/check" "$tmp/worker" "${1:-}"
done
