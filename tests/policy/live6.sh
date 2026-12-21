#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
lab=$PWD/tests/policy
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cc -std=c11 -Wall -Wextra -Werror -pedantic policy/ownership6.c "$lab/live6.c" -o "$tmp/confirm"
mkdir "$tmp/extra"
aarch64-linux-gnu-gcc -DGUEST -static -std=c11 -Wall -Wextra -Werror -pedantic policy/ownership6.c "$lab/live6.c" -o "$tmp/extra/confirm"
install -m 755 "$lab/downstream-init" "$tmp/extra/downstream-init"
cd "$tmp"
. "$lab/image.sh"
gzip -dc rootfs.cpio.gz >downram
(cd extra; find . -print0 | cpio --null -o --format=newc --owner=0:0) >>downram
sudo unshare --mount --propagation private --net --pid --fork --mount-proc -- /usr/bin/python3 -I -u "$lab/live6.py" "$tmp/confirm"
