#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../emulator/v7.3"
test -s browser-tests.html
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
for width in 320 375 414 768 1366; do
  timeout 45s google-chrome --headless --disable-gpu --no-first-run \
    --user-data-dir="$tmp/profile-$width" --window-size="$width,900" \
    --dump-dom "file://$PWD/browser-tests.html" > "$tmp/out.html"
  result=$(grep -oE '<title>[^<]*</title>' "$tmp/out.html" | head -1 || true)
  echo "$width: $result"
  [[ "$result" == "<title>PASS "*" $width px</title>" ]] || exit 1
done
