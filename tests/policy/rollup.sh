#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
for mode in release sanitized; do
    flags=(-O2)
    if [[ $mode == sanitized ]]; then
        flags=(-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -no-pie)
    fi
    "${CC:-cc}" -std=c11 -Wall -Wextra -Werror -pedantic "${flags[@]}" \
        policy/{usage,rollup}.c tests/policy/rollup.c "${SQLITE_LIB:--lsqlite3}" -o "$tmp/test"
    "$tmp/test" "$tmp/$mode.db"
    if [[ $# == 1 ]]; then
        awk '$1=="USAGE" {print $2,$3,$4}' "$1" | "$tmp/test" "$tmp/$mode-guest.db" guest
    fi
done
