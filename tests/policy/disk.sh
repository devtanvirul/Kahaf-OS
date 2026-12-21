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

# A separate boot reuses the pinned downloads but has no disk or NIC.
cd "$lab/../.."
mkdir "$tmp/reports"
common=(-std=c11 -O2 -Wall -Wextra -Werror -static
        backend/{billing,storage,registry,admin}.c native/credentials.c
        policy/{usage,rollup,collector,scheduler,report,pages,report_service}.c)
libs=(-lsqlite3 -lcrypto -lm -ldl -pthread)
cc "${common[@]}" tests/policy/report_service.c "${libs[@]}" -o "$tmp/reports/report-check"
cc "${common[@]}" native/service.c policy/report_worker.c "${libs[@]}" -o "$tmp/reports/report-worker"
cc -std=c11 -O2 -Wall -Wextra -Werror -static -DPANEL_LIBRARY -DPANEL_REPORT_LAB \
    -DRUNTIME='"/tmp/report-run"' native/panel/adapter.c tests/policy/report_guest.c -o "$tmp/reports/report-probe"
cd "$tmp"
install -m 755 "$lab/report-init" reports/report-init
gzip -dc rootfs.cpio.gz >reportram
(cd reports; find . -print0 | cpio --null -o --format=newc --owner=0:0) >>reportram
timeout 125s qemu-system-aarch64 -machine virt -cpu cortex-a53 -m 256M \
    -display none -serial stdio -monitor none -no-reboot -nic none \
    -kernel generic-kernel.bin -initrd reportram \
    -append 'console=ttyAMA0 rdinit=/report-init kahaf_reports=1 panic=1 quiet' \
    </dev/null | tee report.log
grep -qx 'REPORT_GUEST_PASS' <(tr -d '\r' <report.log)
