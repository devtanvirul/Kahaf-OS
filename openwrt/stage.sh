#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
target=${1:?absolute new package directory}
[[ "$target" == /* ]]
mkdir "$target"
mkdir -p "$target"/src/{backend,native}
cp openwrt/kahaf-admin/Makefile "$target/"
cp backend/*.{c,h} "$target/src/backend/"
cp native/{bootstrap.c,identity.c,credentials.c,credentials.h,refuse.h,service.c,service.h,status.c,status.h,worker.c} "$target/src/native/"
cp -R openwrt/kahaf-admin/files "$target/"
mkdir -p "$target/src/panel"
cp native/management.{c,h} native/{refuse,look}.h native/panel/{adapter.c,panel.h,overview.h,usage.h,transfer.h,firmware.h,bundle.h,stay.h,watch.h,https.c,enroll.c,enroll.h,enroll.html,enroll.js} host/theme.js "$target/src/panel/"
# The older styles lie in a layer, so a rule of lux.css wins.
{ echo '@layer river{'; cat host/style.css; echo '}'; cat host/lux.css; } > "$target/src/panel/style.css"
sed 's|^<script src="/app.js" defer>|<script src="/theme.js"></script>\n&|' host/index.html > "$target/src/panel/index.html"
grep -qF '<script src="/theme.js"></script>' "$target/src/panel/index.html"
# The pages name the version of the package that they came with.
version=$(sed -n 's/^PKG_VERSION:=//p' openwrt/kahaf-admin/Makefile)-r$(sed -n 's/^PKG_RELEASE:=//p' openwrt/kahaf-admin/Makefile)
[[ "$version" =~ ^[0-9.]+-r[0-9]+$ ]]
# Comments that fill a line and the space in front of a line say nothing to a
# browser. A text over several lines would lose its spaces, so there may be none.
lean() {
    awk '{ if (gsub(/`/, "`") % 2) { print "Text over several lines: " $0 > "/dev/stderr"; exit 1 } sub(/^[ \t]+/, "") } /^\/\// || /^$/ { next } { print }'
}
known() { printf 'const kahafVersion = "%s";\n' "$version"; }
{ cat native/panel/transport.js; known; cat host/{app,art,shell,health,overview,arrange,stay}.js; } | lean > "$target/src/panel/app.js"
# Packaged billing writer. Name each source so no lab driver can slip in.
mkdir -p "$target"/src/{policy,billing}
for unit in usage rollup collector scheduler usage_store report pages report_service \
    payment payment_worker collection payment_note customer_review rates portal_page portal_settings \
    backups archive clock guard portal leases records nearby probe find switches preview cleanup seen totals device_totals hours hours_view foreign live live_state guest_code watch payqr claims told extra bot_link drive_state words samples wording; do
    cp "policy/$unit.c" "$target/src/policy/"
done
cp policy/*.h "$target/src/policy/"
# Customer portal. No panel, session or credential source belongs here.
mkdir -p "$target/src/portal"
cp portal/*.{c,h} native/management.{c,h} native/look.h "$target/src/portal/"
# Pictures and fonts of both, see native/look.h.
mkdir "$target/src/look"
cp host/look/*.{webp,woff2} host/look/OFL.txt "$target/src/look/"
# Traffic collector. A separate program, so it stays out of the billing build.
cp policy/{traffic_state,live_state}.c "$target/src/policy/"
mkdir "$target/src/traffic"
cp traffic/{main,meter,recorder,nft,split,follow,hours,live,peek}.c traffic/{meter,recorder,nft,split,follow,hours,live,peek}.h "$target/src/traffic/"
# Root helper for three options and customer Wi-Fi, DHCP and restarts. Nothing else may run as root for the panel.
mkdir "$target/src/control"
cp control/{main,tool,lookup,guard,wifi,radio,guest,reach,dhcp,uplink,schedule,setting,firmware}.c control/{control,tool,lookup,guard,wifi,radio,guest,reach,dhcp,uplink,schedule,setting,firmware}.h "$target/src/control/"
# LuCI page for the first setup and its root helper.
mkdir "$target/src/setup"
cp setup/main.c "$target/src/setup/"
# Copies of the whole setup for the owner's Google Drive, and the way back.
mkdir "$target/src/drive"
cp drive/{main,pack,post}.c drive/drive.h "$target/src/drive/"
# Access enforcement. It shares the nft, start-up and store helpers above.
mkdir "$target/src/enforce"
cp enforce/{main,gate,share,decide,open}.c enforce/{gate,share,decide,open}.h "$target/src/enforce/"
# Telegram bot of the owner. It speaks to the billing worker as the panel does,
# through native/panel/adapter.c, and has no listener.
mkdir "$target/src/bot"
cp bot/{main,screens,page,desk,telegram,json}.c bot/{screens,page,desk,telegram,json}.h "$target/src/bot/"
# Keeps other address servers off the ports of the customer network.
mkdir "$target/src/ports"
cp ports/{main,rules,addresses}.c ports/{rules,addresses}.h "$target/src/ports/"
{ cat native/panel/{billing,transport,usage}.js; known; cat host/{app,reports,payments,find,clock,backups,records,art,phone,shell,health,overview,preview,foreign,nearby,check,totals,hours,today,wifi,home,radio,guest,reach,dhcp,uplink,system,restart,keep,database,line,console,telegram}.js native/panel/{traffic,access}.js host/{arrange,live,cards,attention,claims,later,tariff,collect,dues,batch,journal,book,folio,summary,voucher,monitor,tools,flash,scan,payqr,words,quick,stay,device,pocket,charts,order}.js; } | lean > "$target/src/billing/app.js"
{ echo '@layer river{'; cat host/{style,reports,order}.css; echo '}'; cat host/lux.css; } > "$target/src/billing/style.css"
cp host/theme.js "$target/src/billing/"
# A style needs no comments either. The second line refuses one that is left.
for style in "$target"/src/{panel,billing}/style.css; do
    sed -i -E 's#/\*([^*]|\*[^/])*\*/##g; s/^[ \t]+//; /^$/d' "$style"
    if grep -nF '/*' "$style"; then echo "A comment over several lines" >&2; exit 1; fi
done
# With the tools of openwrt/pack/install.sh the scripts get shorter and the gzip
# streams tighter. The image is always built with them (KAHAF_PACK=1).
if [[ -d openwrt/pack/node_modules/terser ]]; then
    node openwrt/pack/pack.mjs "$target"/src/{panel,billing}/app.js
elif [[ ${KAHAF_PACK:-0} == 1 ]]; then echo "Run openwrt/pack/install.sh first" >&2; exit 1; fi
# Packed copies. The package installs only these.
for asset in "$target"/src/panel/{index.html,app.js,style.css,theme.js,enroll.html,enroll.js} "$target"/src/billing/{app.js,style.css,theme.js}; do
    gzip -9nc "$asset" > "$asset.gz"
done
if python3 -c 'import zopfli.gzip' 2>/dev/null; then
    python3 - "$target"/src/{panel,billing}/{app.js,style.css} <<'PY'
import gzip
import sys
from pathlib import Path
import zopfli.gzip

for name in sys.argv[1:]:
    packed, plain = Path(name + ".gz"), Path(name).read_bytes()
    small = zopfli.gzip.compress(plain, numiterations=15)
    assert gzip.decompress(small) == plain
    if len(small) < packed.stat().st_size:
        packed.write_bytes(small)
PY
elif [[ ${KAHAF_PACK:-0} == 1 ]]; then echo "Run openwrt/pack/install.sh first" >&2; exit 1; fi
