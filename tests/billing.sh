#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
flags=(-std=c11 -Wall -Wextra -Werror -pedantic backend/billing.c tests/billing.c)
for mode in release sanitized; do
  opts=(-O2)
  if [[ $mode == sanitized ]]; then
    opts=(-O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -no-pie)
  fi
  "${CC:-cc}" "${flags[@]}" "${opts[@]}" -o "$tmp/test"
  "$tmp/test"
  node tests/parity.cjs "$tmp/test"
done
