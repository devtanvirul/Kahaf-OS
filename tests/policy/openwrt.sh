#!/usr/bin/env bash
# Standalone disposable guest. No SDK, block devices or real network adapters.
set -euo pipefail
cd "$(dirname "$0")/../.."
lab=$PWD/tests/policy
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cc -std=c11 -Wall -Wextra -Werror -O2 backend/{billing,storage,registry}.c \
    "$lab/snapshot.c" "${SQLITE_LIB:--lsqlite3}" -o "$tmp/snapshot"
if [[ ${1:-} == turnover ]]; then
    cc -std=c11 -O2 -Wall -Wextra -Werror policy/{usage,rollup,collector,scheduler,usage_store,ingest,report,pages}.c \
        "$lab/ingest.c" "${SQLITE_LIB:--lsqlite3}" -o "$tmp/ingest"
fi
cd "$tmp"
mkdir extra
./snapshot fixture.db >extra/decisions
install -m 755 "$lab/guest-init" extra/policy-init
install -m 644 "$lab/shared.sh" extra/shared.sh
install -m 644 "$lab/dhcp.sh" extra/dhcp.sh
install -m 755 "$lab/dhcp-hook" dhcp-hook
aarch64-linux-gnu-gcc -std=c11 -Os -Wall -Wextra -Werror -static \
    "$lab/../../policy/leases.c" "$lab/emit.c" -o extra/lease-emit
install -m 644 "$lab/cold.sh" extra/cold.sh
install -m 644 "$lab/watch.sh" extra/watch.sh
aarch64-linux-gnu-gcc -std=c11 -Os -Wall -Wextra -Werror -static \
    "$lab/../../policy/leases.c" "$lab/../../policy/monitor.c" "$lab/../../policy/source.c" "$lab/watch.c" -o extra/lease-watch
if [[ ${1:-} == turnover ]]; then
    install -m 644 "$lab/turnover.sh" extra/turnover.sh
    install -m 644 "$lab/handover.sh" extra/handover.sh
    aarch64-linux-gnu-gcc -std=c11 -Os -Wall -Wextra -Werror -static "$lab/../../policy/usage.c" "$lab/usage.c" -o extra/usage
    aarch64-linux-gnu-gcc -std=c11 -Os -Wall -Wextra -Werror -static "$lab/../../policy/generation.c" -o extra/ids
    aarch64-linux-gnu-gcc -std=c11 -Os -Wall -Wextra -Werror -static \
        "$lab/../../policy/ownership6.c" "$lab/grant6.c" -o extra/grant6
fi
. "$lab/image.sh"
gzip -dc rootfs.cpio.gz >ramdisk
(cd extra; find . -print0 | cpio --null -o --format=newc --owner=0:0) >>ramdisk
if [[ ${1:-} == turnover ]]; then
    sudo unshare --net -- timeout 120s /usr/bin/python3 -I -u "$lab/guest.py" turnover
    sudo unshare --net -- timeout 155s /usr/bin/python3 -I -u "$lab/guest.py" handover | tee handover.log | \
        ./ingest "$tmp/fixture.db" "$tmp/live.db" --live || { tail -60 handover.log; exit 1; }
    cat handover.log
    bash "$lab/rollup.sh" "$tmp/handover.log" "$tmp/fixture.db"
    exit 0
fi
sudo unshare --net -- timeout 150s /usr/bin/python3 -I -u "$lab/guest.py"
sudo unshare --net -- timeout 210s /usr/bin/python3 -I -u "$lab/guest.py" shared | tee first.log
grep -Eq "^SHAPING_INVENTORY tc=(absent|readable) htb=(loaded|file|unobserved) flower=(loaded|file|unobserved)" first.log
# Only the unprivileged runner writes the second initramfs.
mkdir retained
awk '/^RETAIN_BOOT / {print $2}' first.log >retained/previous
sed -n 's/^RETAIN_LEASE //p' first.log >retained/stale
test "$(wc -l <retained/previous)" = 1
test "$(wc -l <retained/stale)" = 3
./snapshot fixture.db --reopen >retained/decisions
grep '^renewed ' extra/decisions | cmp - retained/decisions
echo PASS retained SQLite decisions
gzip -dc rootfs.cpio.gz >coldram
cp retained/* extra/
(cd extra; find . -print0 | cpio --null -o --format=newc --owner=0:0) >>coldram
sudo unshare --net -- timeout 100s /usr/bin/python3 -I -u "$lab/guest.py" cold
