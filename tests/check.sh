#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
sha256sum -c tests/baseline.sha256
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cp -R emulator/v7.3/. "$tmp/"
cp emulator/Kahaf-OS-v7.3.html "$tmp/"
node "$tmp/test.cjs"
node tests/policy/report_chart.cjs
node tests/scan.cjs
node tests/dues.cjs
node tests/river.cjs
python3 tests/landscape.py
node tests/luci_customer.cjs
node tests/luci_setup.cjs
node tests/luci_remote.cjs
node tests/luci_drive.cjs
node tests/drive_google.cjs
cd emulator/v7.3
node build.cjs
node test.cjs
node test-ui.cjs
test -s browser-tests.html
