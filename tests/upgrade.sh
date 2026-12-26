#!/usr/bin/env bash
# From the released 0.54.0 to this version and back, with 62 made-up customers.
# The old programs write the records. What sysupgrade keeps goes through an
# archive as it does on the router. Then the new programs run on it, restart,
# run on a full disk and restore an old backup, and the old programs run again.
# Every record must be the same after each step. No router is involved.
#   OLD=COMMIT  the source of the version that is upgraded
set -euo pipefail
cd "$(dirname "$0")/.."
old=${OLD:-dd12016044036da3b02c8d2f6f1153a80f9ade17}
git cat-file -e "$old^{commit}" 2>/dev/null || git fetch -q --depth 1 origin "$old"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
chmod 755 "$tmp"
mkdir "$tmp/source"
git archive "$old" | tar -x -C "$tmp/source"
grep -qx 'PKG_VERSION:=0.54.0' "$tmp/source/openwrt/kahaf-admin/Makefile"
sql=${SQLITE_LIB:--lsqlite3}
cc=("${CC:-cc}" -std=c11 -Wall -Wextra -Werror -pedantic -O2)
for one in old new; do
    from=$PWD; [[ $one == new ]] || from=$tmp/source
    (cd "$from" && bash openwrt/stage.sh "$tmp/$one-pkg")
    src=$tmp/$one-pkg/src
    mkdir "$tmp/$one"
    "${cc[@]}" "$src"/backend/*.c "$src"/native/*.c "$sql" -lcrypto -o "$tmp/$one/admin" &
    "${cc[@]}" -DBILLING_WRITER -DCLOCK_TEST_STATUS="\"$tmp/clock-test\"" -DCONTROL_DIR="\"$tmp/control\"" -DNEARBY_LEASES="\"$tmp/leases\"" \
        "$src"/backend/*.c "$src"/policy/*.c "$src"/native/{credentials,service,status}.c "$sql" -lcrypto -o "$tmp/$one/billing" &
    units=()
    for unit in usage rollup collector scheduler usage_store traffic_state hours live_state; do
        [[ ! -e $src/policy/$unit.c ]] || units+=("$src/policy/$unit.c")
    done
    "${cc[@]}" -DLOCK="\"$tmp/lock\"" -Wl,--wrap=adjtimex -DTRAFFIC_PERIOD=4 -DTRAFFIC_SETTLE=1 -DTRAFFIC_VERIFY=2 \
        "$src"/traffic/*.c "${units[@]}" "$from/tests/traffic/clock.c" "$sql" -o "$tmp/$one/traffic" &
done
# The records are written with the functions of the old version.
"${cc[@]}" -I"$tmp/source" -x c <(sed "s#\"\.\./#\"$tmp/source/#" tests/customers.c) -x none \
    "$tmp"/source/{backend/{billing,storage,registry},policy/{payment_note,portal_settings,portal_page,portal,rates,guard,leases}}.c \
    "$sql" -o "$tmp/customers" &
for job in $(jobs -p); do wait "$job"; done
echo 65 >"$tmp/clock-test"
cp openwrt/kahaf-admin/files/kahaf.keep "$tmp/new.keep"
cp "$tmp/source/openwrt/kahaf-admin/files/kahaf.keep" "$tmp/old.keep"
run=(unshare --net --mount -- env PYTHONDONTWRITEBYTECODE=1 "$(command -v python3)" tests/upgrade.py "$tmp" "$(id -u)" "$(id -g)")
if [[ $(id -u) != 0 ]]; then run=(sudo "${run[@]}"); fi
"${run[@]}"
