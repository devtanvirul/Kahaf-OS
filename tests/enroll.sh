#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
flags=(-O2)
if [[ ${SANITIZE:-0} == 1 ]]; then
    flags=(-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -no-pie)
fi
for variant in failure real; do
    exe=$PWD/native/kahaf-admin
    args=()
    if [[ $variant == failure ]]; then
        exe=$tmp/nonexistent
        args=(failure)
    elif [[ ${1:-} == failure-only ]]; then
        break
    fi
    mkdir -m 700 "$tmp/$variant"
    "${CC:-cc}" -std=c11 -Wall -Wextra -Werror -pedantic "${flags[@]}" -Inative/panel \
        -DHOME_DIR="\"$tmp/$variant\"" -DADMIN="\"$exe\"" \
        tests/enroll.c native/panel/enroll.c -lcrypto -o "$tmp/test"
    "$tmp/test" "${args[@]}"
done
