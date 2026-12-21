#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
lab=$PWD/tests/policy
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cc -std=c11 -Wall -Wextra -Werror -pedantic policy/ownership6.c "$lab/live6.c" -o "$tmp/confirm"
cd "$tmp"
sudo unshare --mount --propagation private --net --pid --fork --mount-proc -- /usr/bin/python3 -I -u "$lab/live6.py" "$tmp/confirm"
