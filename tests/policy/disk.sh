#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
test "$(uname -m)" = aarch64
lab=$PWD/tests/policy
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
mkdir "$tmp/extra"
if ! command -v pkg-config >/dev/null || ! pkg-config --exists openssl; then
    bash "$lab/install-lab.sh" pkg-config libssl-dev
fi
read -ra crypto <<<"$(pkg-config --static --libs openssl)"
cc -std=c11 -O2 -Wall -Wextra -Werror -static backend/{billing,storage,registry,admin}.c \
    native/credentials.c policy/mode_control.c "$lab/mode_disk.c" -lsqlite3 -lm -ldl -pthread "${crypto[@]}" -o "$tmp/extra/mode-disk"
for src in snapshot disk; do
    cc -std=c11 -O2 -Wall -Wextra -Werror -static backend/{billing,storage,registry}.c \
        "$lab/$src.c" -lsqlite3 -lm -ldl -pthread -o "$tmp/extra/$src"
done
cc -std=c11 -O2 -Wall -Wextra -Werror -static -DPAIR_OFFLINE_LAB \
    backend/{billing,storage,registry,snapshot,impact}.c \
    policy/{pair,history,usage,rollup,collector,scheduler,usage_store}.c \
    "$lab/paired_disk.c" -Wl,--wrap=renameat2 -lsqlite3 -lm -ldl -pthread -o "$tmp/extra/paired-disk"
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

# A separate boot reuses the pinned downloads but uses only two private TAP links and no disk.
cd "$lab/../.."
if ! command -v ping >/dev/null || ! command -v ip >/dev/null || ! pkg-config --exists openssl; then
    bash "$lab/install-lab.sh" iproute2 iputils-ping pkg-config libssl-dev
fi
if ! command -v udhcpc >/dev/null; then bash "$lab/install-lab.sh" udhcpc; fi
mkdir "$tmp/reports"
common=(-std=c11 -O2 -Wall -Wextra -Werror -static
        backend/{billing,storage,registry,admin}.c native/credentials.c
        policy/{usage,rollup,collector,scheduler,usage_store,report,pages,report_service}.c)
read -ra crypto <<<"$(pkg-config --static --libs openssl)"
libs=(-lsqlite3 -lm -ldl -pthread "${crypto[@]}")
cc -std=c11 -O2 -Wall -Wextra -Werror -static "$lab/mode_guest.c" -o "$tmp/reports/mode-probe"
cc -std=c11 -O2 -Wall -Wextra -Werror -static -DMODE_FEED_PRODUCER \
    "$lab/mode_evidence.c" "$lab/mode_link.c" policy/{source,leases}.c -o "$tmp/reports/mode-feed"
cc -std=c11 -O2 -Wall -Wextra -Werror -static -DMODE_ADVERTISE "$lab/mode_link.c" -o "$tmp/reports/mode-ra"
cc "${common[@]}" -DMODE_GUEST_EVIDENCE native/service.c policy/{mode_control,mode_service,leases,ownership6}.c \
    "$lab/mode_evidence.c" "$lab/mode_socket.c" \
    "${libs[@]}" -o "$tmp/reports/mode-worker"
cc "${common[@]}" tests/policy/report_service.c "${libs[@]}" -o "$tmp/reports/report-check"
cc "${common[@]}" native/service.c policy/report_worker.c "${libs[@]}" -o "$tmp/reports/report-worker"
cc -std=c11 -O2 -Wall -Wextra -Werror -static -DPANEL_LIBRARY -DPANEL_REPORT_LAB \
    -DRUNTIME='"/tmp/report-run"' native/panel/adapter.c tests/policy/report_guest.c -o "$tmp/reports/report-probe"
cc -std=c11 -O2 -Wall -Wextra -Werror -static -DPANEL_LIBRARY -DPANEL_REPORT_LAB -DREPORT_GUEST \
    -Inative -DRUNTIME='"/tmp/report-run"' -DTLS_DIR='"/report-tls/"' -DASSETS='"/report-ui/"' \
    native/panel/{adapter,https,enroll}.c native/management.c "${crypto[@]}" -o "$tmp/reports/report-https"
cc -std=c11 -O2 -Wall -Wextra -Werror -static -DPANEL_LIBRARY -DPANEL_REPORT_LAB -DPANEL_MODE_LAB -DREPORT_GUEST \
    -Inative -DRUNTIME='"/tmp/mode-run"' -DTLS_DIR='"/mode-tls/"' -DASSETS='"/mode-ui/"' \
    native/panel/{adapter,https,enroll}.c native/management.c "${crypto[@]}" -o "$tmp/reports/mode-https"
mkdir "$tmp/reports/mode-ui" "$tmp/reports/mode-tls"
cp host/mode.html "$tmp/reports/mode-ui/index.html"
cp host/mode.css "$tmp/reports/mode-ui/style.css"
cp host/mode.js "$tmp/reports/mode-ui/app.js"
mkdir "$tmp/reports/report-ui" "$tmp/reports/report-tls"
cp host/index.html "$tmp/reports/report-ui/"
cat native/panel/{transport,usage}.js host/{app,reports}.js > "$tmp/reports/report-ui/app.js"
cat host/{style,reports}.css > "$tmp/reports/report-ui/style.css"
cd "$tmp"
umask 077
openssl rand -hex 24 | tr -d '\n' >reports/mode-secret
openssl rand -hex 16 >reports/report-secret
openssl req -x509 -newkey ec -pkeyopt ec_paramgen_curve:P-256 -nodes -days 1 \
    -subj /CN=lab -addext 'subjectAltName=IP:10.23.1.1' \
    -keyout reports/report-tls/server.key -out reports/report-tls/server.crt
openssl req -x509 -newkey ec -pkeyopt ec_paramgen_curve:P-256 -nodes -days 1 \
    -subj /CN=mode -addext 'subjectAltName=IP:10.23.1.3' \
    -keyout reports/mode-tls/server.key -out reports/mode-tls/server.crt
chmod 644 reports/mode-tls/server.crt
chmod 644 reports/report-tls/server.crt
mkdir -p reports/etc/init.d
chmod 755 reports/etc reports/etc/init.d
install -m 755 "$lab/report-procd" reports/etc/init.d/reportlab
install -m 755 "$lab/report-init" reports/report-init
gzip -dc rootfs.cpio.gz >reportram
(cd reports; find . -print0 | cpio --null -o --format=newc --owner=0:0) >>reportram
sudo unshare --net -- bash "$lab/../../openwrt/lab/network.sh" --mode-bindings timeout 335s \
    /usr/bin/python3 -I -u "$lab/report_https.py" \
    qemu-system-aarch64 -machine virt -cpu cortex-a53 -m 512M \
    -display none -serial stdio -monitor none -no-reboot \
    -netdev tap,id=n1,ifname=tap1,script=no,downscript=no -device virtio-net-pci,netdev=n1,romfile=,mac=52:54:00:00:00:01 \
    -netdev tap,id=n2,ifname=tap2,script=no,downscript=no -device virtio-net-pci,netdev=n2,romfile=,mac=52:54:00:00:00:02 \
    -device virtio-rng-device -kernel generic-kernel.bin -initrd reportram \
    -append 'console=ttyAMA0 rdinit=/report-init kahaf_reports=1 panic=1 quiet' || {
    tail -50 report.log
    exit 1
}
grep -E '^PASS |^REPORT_GUEST_PASS' report.log
grep -qx 'REPORT_GUEST_PASS' <(tr -d '\r' <report.log)
grep -q '^PASS procd report recovery ' report.log
grep -q '^PASS supervised stop ' report.log
grep -q '^PASS observed dnsmasq lease' report.log
grep -q '^PASS separate DHCP generation' report.log
grep -q '^PASS panel switches both' report.log
grep -q '^PASS dedicated mode panel' report.log
grep -q '^PASS renewed mode service' report.log
grep -q '^PASS live dnsmasq deadline' report.log
grep -q '^PASS same producer reacquisition' report.log
grep -q '^PASS source loss invalidates' report.log
grep -q '^PASS absent producer prevents switch' report.log
grep -q '^PASS supervised binding challenges,' report.log
grep -q '^PASS mode respawn,' report.log
grep -q '^PASS isolated mode procd' report.log
