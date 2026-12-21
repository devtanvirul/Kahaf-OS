#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
test "$(uname -m)" = aarch64
lab=$PWD/tests/policy
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
mkdir "$tmp/extra"
for src in snapshot disk; do
    cc -std=c11 -O2 -Wall -Wextra -Werror -static backend/{billing,storage,registry}.c \
        "$lab/$src.c" -lsqlite3 -lm -ldl -pthread -o "$tmp/extra/$src"
done
cc -std=c11 -O2 -Wall -Wextra -Werror -static policy/generation.c -o "$tmp/extra/ids"
cd "$tmp"
mv extra/disk extra/disk-test
install -m 755 "$lab/disk-init" extra/disk-init
. "$lab/image.sh"
gzip -dc rootfs.cpio.gz >diskram
(cd extra; find . -print0 | cpio --null -o --format=newc --owner=0:0) >>diskram
truncate -s 48M state.raw
mkfs.ext4 -q -F -O ^orphan_file state.raw
timeout 120s python3 -I -u "$lab/disk.py"
