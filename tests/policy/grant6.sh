#!/usr/bin/env bash
# Host regression tests with the same SQLite decisions as the guest.
set -euo pipefail
cd "$(dirname "$0")/../.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
"${CC:-cc}" -std=c11 -pedantic -Wall -Wextra -Werror -O1 -g -fsanitize=address,undefined \
    -fno-sanitize-recover=all -no-pie policy/ownership6.c tests/policy/grant6.c -o "$tmp/grant"
bash tests/policy.sh --records-only | grep '^renewed ' >"$tmp/decisions"
cd "$tmp"
now=$(date +%s)
expiry=$((now+600))
printf '%s\n' "2 fd90:3::2 $expiry" "3 fd90:3::3 $expiry" "4 fd90:3::4 $expiry" \
    "6 fd90:3::6 $expiry" "3 fd90:3::7 $now" "3 fd90:4::9 $expiry" >rows
./grant 7 <rows >result
test "$(wc -l <result)" = 4
for n in 3 6; do
    grep -Fq "send6 { 02:00:00:00:00:0$n . fd90:3::$n timeout 60s }" result
    grep -Fq "recv6 { fd90:3::$n timeout 60s }" result
done
for n in 3 4; do
    { cat rows; echo "$n fd90:3::3 $expiry"; } | ./grant 7 >result
    test "$(grep -c 'fd90:3::6 ' result)" = 2
    test "$(wc -l <result)" = 2
done
for invalid in "3 invalid $expiry" "6 fd90:3::9 $expiry extra" "2 fd90:3::2 -1" "incomplete"; do
    if { cat rows; echo "$invalid"; } | ./grant 7 >result; then exit 1; fi
    test ! -s result
done
echo PASS IPv6 billing, conflict, expiry, invalid inventory and timeout cap
