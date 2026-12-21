#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
"${CC:-cc}" -std=c11 -pedantic -Wall -Wextra -Werror -O1 -g -fsanitize=address,undefined \
    -fno-sanitize-recover=all -no-pie policy/generation.c -o "$tmp/ids"
cd "$tmp"
reject() {
    if ./ids "$1" >out; then exit 1; fi
    test ! -s out
}
reject reserve
./ids init
reject init
pids=()
for i in {1..16}; do ./ids reserve >"pair.$i" & pids+=("$!"); done
for pid in "${pids[@]}"; do wait "$pid"; done
cat pair.* | tr ' ' '\n' | sort -n | cmp - <(seq 32)
test "$(./ids reserve)" = "33 34"
cp generation valid
chmod 644 generation
reject reserve
chmod 600 generation
printf x | dd of=generation bs=1 conv=notrunc status=none
reject reserve
cp valid generation
truncate -s 40 generation
reject reserve
python3 - <<'PY'
from pathlib import Path
import struct
Path('generation').write_bytes(Path('valid').read_bytes()[:36]+struct.pack('=II',65532,0xffffffff ^ 65532))
PY
test "$(./ids reserve)" = "65533 65534"
reject reserve
mv generation saved
ln -s saved generation
reject reserve
echo PASS generation concurrency, restart, boot mismatch, permissions, truncation, exhaustion and symlink
