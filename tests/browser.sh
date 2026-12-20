#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../emulator/v7.3"
test -s browser-tests.html
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
# Chrome desktop clamps small windows. Use a real CSS-pixel viewport per test.
python3 - "$tmp" <<'PY'
from pathlib import Path
from html import escape
import sys
child=Path('browser-tests.html').read_text(encoding='utf-8')
child += '<script>parent.postMessage(document.title,"*")</script>'
for w in (320,375,414,768,1366):
    page = '<!doctype html><meta charset="utf-8"><title>Pending</title><script>onmessage=e=>{if(e.source===frames[0]) document.title=e.data}</script>'
    page += f'<iframe style="border:0;width:{w}px;height:900px" srcdoc="{escape(child)}"></iframe>'
    Path(sys.argv[1],f'{w}.html').write_text(page,encoding='utf-8')
PY
for width in 320 375 414 768 1366; do
  timeout 45s google-chrome --headless --disable-gpu --no-first-run --virtual-time-budget=3000 \
    --user-data-dir="$tmp/profile-$width" --window-size=1500,1000 \
    --dump-dom "file://$tmp/$width.html" > "$tmp/out.html"
  result=$(grep -oE '<title>[^<]*</title>' "$tmp/out.html" | head -1 || true)
  echo "$width: $result"
  [[ "$result" == "<title>PASS "*" $width px</title>" ]] || exit 1
done
