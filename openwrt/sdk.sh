#!/usr/bin/env bash
# Run only in a disposable Linux build directory, never on the router.
set -euo pipefail
export LC_ALL=C
repo=$(cd "$(dirname "$0")/.." && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
trap 'echo "sdk.sh: line $LINENO failed: $BASH_COMMAND" >&2' ERR
cd "$work"
url=https://downloads.openwrt.org/releases/25.12.6/targets/mediatek/filogic
sdk=openwrt-sdk-25.12.6-mediatek-filogic_gcc-14.3.0_musl.Linux-x86_64.tar.zst
if [[ ${1:-} == install ]]; then
  url=https://downloads.openwrt.org/releases/25.12.6/targets/armsr/armv8
  sdk=openwrt-sdk-25.12.6-armsr-armv8_gcc-14.3.0_musl.Linux-x86_64.tar.zst
fi
fetch() {
  echo "Checking $1"
  if [[ -n ${SDK_ARCHIVE:-} && "$1" == "$sdk" && -f "$SDK_ARCHIVE" ]]; then
    cp "$SDK_ARCHIVE" "$1"
  else
    bash "$repo/openwrt/fetch.sh" "$url/$1" "$1" 35
  fi
  echo "$2  $1" | sha256sum -c -
}
fetch version.buildinfo 47cc6a2e45cd952f6b4d5edaf3ba2259a038a8f7f834b37edcdac78f97078c9c
fetch feeds.buildinfo 037f68494e8cf059f7cb49dbce7e0f73a3da4db1e73b2b8b7477ff2d2676f40b
grep -Fx 'r33311-981c978eff' version.buildinfo
if [[ ${1:-} == install ]]; then
  fetch profiles.json 7bde6bd0c4255c17cd9628d407a2d0bd2a5e3000d131bba0b5f46faaa646a733
  jq -e '.target=="armsr/armv8" and .arch_packages=="aarch64_generic" and
    .version_number=="25.12.6" and .version_code=="r33311-981c978eff"' profiles.json
  fetch "$sdk" cbf3343bc3d6dc6180fc84077b966c13596a79904adaadbfe68409d563b0b596
else
  fetch profiles.json 7777650dad424408da530c4702fd23e53fee8c24f5d95dbd2e1ba0d443b88724
  jq -e '.target=="mediatek/filogic" and .arch_packages=="aarch64_cortex-a53" and
    .version_number=="25.12.6" and .version_code=="r33311-981c978eff" and
    (.profiles["cudy_wr3000s-v1"].supported_devices|index("cudy,wr3000s-v1")!=null)' profiles.json
  jq '{target,arch_packages,version_code,version_number,board:.profiles["cudy_wr3000s-v1"].supported_devices}' profiles.json
  # The test profile is a fixed negative/positive control, never an inference
  # about the owner's installed layout. No file is published or executed.
  profile=cudy_wr3000s-v1
  image=$(jq -er --arg p "$profile" '[.profiles[$p].images[] | select(.type=="sysupgrade")] |
    select(length==1) | .[0].name' profiles.json)
  [[ "$image" =~ ^openwrt-25\.12\.6-mediatek-filogic-cudy_wr3000s-v1-[a-zA-Z0-9._-]+$ ]]
  digest=$(jq -er --arg p "$profile" '.profiles[$p].images[] | select(.type=="sysupgrade") | .sha256' profiles.json)
  fetch "$image" "$digest"
  check="$repo/firmware/check-update.sh"
  bash "$check" "$profile" profiles.json "$image"
  reject_image() {
    if bash "$check" "$@"; then echo "Unexpected image acceptance"; exit 1; fi
  }
  reject_image cudy_wr3000s-v1-ubootmod profiles.json "$image"
  reject_image unknown profiles.json "$image"
  cp profiles.json altered.json
  echo >>altered.json
  reject_image "$profile" altered.json "$image"
  mkdir mismatch
  ln -s "../$image" "mismatch/$image"
  reject_image "$profile" profiles.json "mismatch/$image"
  mv "mismatch/$image" mismatch/link
  cp "$image" "mismatch/$image"
  truncate -s -1 "mismatch/$image"
  reject_image "$profile" profiles.json "mismatch/$image"
  reject_image "$profile" profiles.json version.buildinfo
  echo "PASS offline reference, wrong layout, unknown profile, changed metadata, symlink and truncation"
  fetch "$sdk" 1c04ac47bdfc361d6aab299eb520d570e368013dedcb8d29cf39dc7168ae642e
fi
if [[ -n ${SDK_ARCHIVE:-} ]]; then cp "$sdk" "$SDK_ARCHIVE"; fi
mkdir sdk
tar --zstd -xf "$sdk" --strip-components=1 -C sdk
packages=$(awk '$2=="packages"{split($3,a,"^");print a[2]}' feeds.buildinfo)
[[ "$packages" == 093d551675b1119a06ef224d419905e8d6b2af1a ]]
checkout() {
  git init -q "$1"
  git -C "$1" fetch -q --depth=1 "https://github.com/openwrt/$1.git" "$2"
  git -C "$1" checkout -q --detach FETCH_HEAD
  git -C "$1" rev-parse HEAD
}
checkout openwrt refs/tags/v25.12.6
[[ $(git -C openwrt rev-parse HEAD) == 64900e756efa667774214f9c6b17c113222e01f7 ]]
grep -F 'r33311-981c978eff' openwrt/include/version.mk
cmp feeds.buildinfo openwrt/feeds.conf.default || grep -F "packages.git^$packages" openwrt/feeds.conf.default
checkout packages "$packages"
cd sdk
printf 'src-link base %s/openwrt/package\nsrc-link packages %s/packages\n' "$work" "$work" >feeds.conf
bash "$repo/openwrt/pack/install.sh"
KAHAF_PACK=1 bash "$repo/openwrt/stage.sh" "$PWD/package/kahaf-admin"
run() {
  echo "Running $*"
  if ! "$@" >"$work/log" 2>&1; then
    grep -Ei 'error:|failed to build|not found|no rule to make' "$work/log" | tail -20 || true
    tail -35 "$work/log"
    exit 1
  fi
}
run ./scripts/feeds update -a
run ./scripts/feeds install libopenssl libsqlite3
cat >.config <<'CONFIG'
CONFIG_ALL=n
CONFIG_ALL_NONSHARED=n
CONFIG_ALL_KMODS=n
CONFIG_AUTOREMOVE=n
CONFIG_SIGNED_PACKAGES=n
CONFIG_PACKAGE_kahaf-admin=m
CONFIG_PACKAGE_libopenssl=m
CONFIG_PACKAGE_libsqlite3=m
CONFIG_PACKAGE_ca-bundle=m
CONFIG
run make defconfig
grep -E '^CONFIG_(TARGET_ARCH_PACKAGES|USE_APK|PACKAGE_(kahaf-admin|libopenssl|libsqlite3))=' .config
grep -q '^CONFIG_PACKAGE_kahaf-admin=m' .config
run make -j"$(nproc)" package/kahaf-admin/compile V=s
find bin -name "*.apk" -printf "%f\n" | sort
mapfile -t output < <(find bin -name 'kahaf-admin-*.apk')
[[ ${#output[@]} == 1 ]]
apk=${output[0]}
sha256sum "$apk"
stat -c '%n %s bytes' "$apk"
payload="$work/payload"
mkdir "$payload"
# Only for the package created in this job. No target install or keyring change.
staging_dir/host/bin/apk extract --allow-untrusted --destination "$payload" "$apk"
binary="$payload/usr/libexec/kahaf/admin"
test -x "$binary"
test -x "$payload/usr/libexec/kahaf/panel.cgi"
test -x "$payload/etc/init.d/kahaf-https"
# The clock check reads the kernel only. No test status can replace it.
# The package build strips section headers, so look for the imported name.
grep -aqw adjtimex "$payload/usr/libexec/kahaf/billing"
for program in billing httpsd-billing portal traffic policy control; do
  test -x "$payload/usr/libexec/kahaf/$program"
  readelf -h "$payload/usr/libexec/kahaf/$program" | grep -E 'Machine:.*AArch64'
  # Lab stores, drivers and fixed lab addresses must never reach the package.
  if grep -aqE 'payments-lab|isolated-writer|clock-test|ledger-(candidate|stage)|10\.23\.' "$payload/usr/libexec/kahaf/$program"; then exit 1; fi
done
# The customer program carries no admin route, cookie, credential or crypto code.
if grep -aqE '/api/|kahaf_session|Set-Cookie|admin\.verifier|control\.sock|server\.key|portal-lab|192\.0\.2\.' "$payload/usr/libexec/kahaf/portal"; then exit 1; fi
if readelf -d "$payload/usr/libexec/kahaf/portal" | grep -E 'NEEDED.*(libssl|libcrypto)'; then exit 1; fi
test -x "$payload/etc/init.d/kahaf-portal"
cmp "$payload/etc/init.d/kahaf-portal" "$repo/openwrt/kahaf-admin/files/kahaf-portal.init"
# The pages are there once, packed, and are the ones of this source.
for asset in billing/{app.js,style.css,theme.js} panel/{index.html,app.js,style.css,theme.js,enroll.html,enroll.js}; do
  gzip -dc "$payload/usr/share/kahaf/$asset.gz" | cmp - "package/kahaf-admin/src/$asset"
done
gzip -dc "$payload/usr/share/kahaf/billing/index.html.gz" | cmp - package/kahaf-admin/src/panel/index.html
diff -r "$payload/usr/share/kahaf/look" package/kahaf-admin/src/look
if find "$payload/usr/share/kahaf" -path '*/look' -prune -o -type f ! -name '*.gz' -print | grep -q .; then exit 1; fi
# The Telegram bot: one address, the certificates of the router, no lab server.
test -x "$payload/usr/libexec/kahaf/bot"
readelf -h "$payload/usr/libexec/kahaf/bot" | grep -E 'Machine:.*AArch64'
grep -aqF api.telegram.org "$payload/usr/libexec/kahaf/bot"
grep -aqF /etc/ssl/certs/ca-certificates.crt "$payload/usr/libexec/kahaf/bot"
if grep -aqE 'localhost|roots\.crt|8444' "$payload/usr/libexec/kahaf/bot"; then exit 1; fi
if readelf -d "$payload/usr/libexec/kahaf/bot" | grep -E 'NEEDED.*libsqlite3'; then exit 1; fi
cmp "$payload/etc/init.d/kahaf-bot" "$repo/openwrt/kahaf-admin/files/kahaf-bot.init"
test ! -e "$payload/etc/kahaf"
if find "$payload" -type f \( -name "*.key" -o -name "*.crt" -o -name "*.db" -o -name "*.verifier" \) | grep -q .; then exit 1; fi
readelf -d "$payload/usr/libexec/kahaf/httpsd" | grep "libssl.so.3"
readelf -h "$payload/usr/libexec/kahaf/panel.cgi" | grep -E 'Machine:.*AArch64'
test -x "$payload/etc/init.d/kahaf"
cmp "$payload/etc/init.d/kahaf" "$repo/openwrt/kahaf-admin/files/kahaf.init"
cmp "$payload/etc/init.d/kahaf-traffic" "$repo/openwrt/kahaf-admin/files/kahaf-traffic.init"
cmp "$payload/etc/init.d/kahaf-tunnel" "$repo/openwrt/kahaf-admin/files/kahaf-tunnel.init"
cmp "$payload/etc/init.d/kahaf-luci" "$repo/openwrt/kahaf-admin/files/kahaf-luci.init"
cmp "$payload/etc/init.d/kahaf-renewal" "$repo/openwrt/kahaf-admin/files/kahaf-renewal.init"
test -x "$payload/etc/init.d/kahaf-policy"
cmp "$payload/etc/init.d/kahaf-policy" "$repo/openwrt/kahaf-admin/files/kahaf-policy.init"
grep -aqw adjtimex "$payload/usr/libexec/kahaf/policy"
test -x "$payload/etc/init.d/kahaf-ports"
cmp "$payload/etc/init.d/kahaf-ports" "$repo/openwrt/kahaf-admin/files/kahaf-ports.init"
test -x "$payload/usr/libexec/kahaf/ports"
test -x "$payload/etc/init.d/kahaf-addresses"
cmp "$payload/etc/init.d/kahaf-addresses" "$repo/openwrt/kahaf-admin/files/kahaf-addresses.init"
test -x "$payload/etc/init.d/kahaf-control"
cmp "$payload/etc/init.d/kahaf-control" "$repo/openwrt/kahaf-admin/files/kahaf-control.init"
# LuCI setup page: its helper answers questions and takes no value from the page.
test -x "$payload/usr/libexec/rpcd/kahaf"
readelf -h "$payload/usr/libexec/rpcd/kahaf" | grep -E 'Machine:.*AArch64'
if grep -aqE '10\.23\.|lab-|nobody' "$payload/usr/libexec/rpcd/kahaf"; then exit 1; fi
cmp "$payload/www/luci-static/resources/view/kahaf/setup.js" "$repo/openwrt/kahaf-admin/files/luci/setup.js"
cmp "$payload/www/luci-static/resources/kahaf/customer.js" "$repo/openwrt/kahaf-admin/files/luci/customer.js"
cmp "$payload/www/luci-static/resources/kahaf/remote.js" "$repo/openwrt/kahaf-admin/files/luci/remote.js"
cmp "$payload/www/luci-static/resources/kahaf/drive.js" "$repo/openwrt/kahaf-admin/files/luci/drive.js"
cmp "$payload/www/luci-static/resources/kahaf/script.js" "$repo/openwrt/kahaf-admin/files/luci/script.js"
# The copies for Google Drive speak to two names of Google and to nobody else.
test -x "$payload/usr/libexec/rpcd/kahaf-drive"
readelf -h "$payload/usr/libexec/rpcd/kahaf-drive" | grep -E 'Machine:.*AArch64'
for one in script.google.com script.googleusercontent.com /etc/ssl/certs/ca-certificates.crt /var/run/kahaf-drive; do grep -aqF "$one" "$payload/usr/libexec/rpcd/kahaf-drive"; done
if grep -aqE 'script\.test|roots\.crt|8445|nobody' "$payload/usr/libexec/rpcd/kahaf-drive"; then exit 1; fi
cmp "$payload/etc/uci-defaults/95_kahaf_luci" "$repo/openwrt/kahaf-admin/files/kahaf-luci.defaults"
cmp "$payload/etc/init.d/kahaf-drive" "$repo/openwrt/kahaf-admin/files/kahaf-drive.init"
cmp "$payload/usr/share/luci/menu.d/kahaf.json" "$repo/openwrt/kahaf-admin/files/luci/menu.json"
cmp "$payload/usr/share/rpcd/acl.d/kahaf.json" "$repo/openwrt/kahaf-admin/files/luci/acl.json"
jq -e '.["kahaf-setup"].read.ubus.kahaf==["status"]' "$payload/usr/share/rpcd/acl.d/kahaf.json"
cmp "$payload/lib/upgrade/keep.d/kahaf" "$repo/openwrt/kahaf-admin/files/kahaf.keep"
cmp "$payload/etc/config/kahaf" "$repo/openwrt/kahaf-admin/files/kahaf.config"
sh "$repo/tests/init.sh" "$repo/openwrt/kahaf-admin/files"
find "$payload" -type f -printf '%P %s bytes\n' | sort
file "$binary"
readelf -h "$binary" | grep -E 'Machine:.*AArch64'
readelf -l "$binary" | grep 'ld-musl-aarch64.so.1'
readelf -d "$binary" | grep NEEDED
readelf -d "$binary" | grep -q 'libsqlite3.so'
readelf -d "$binary" | grep -q 'libcrypto.so'
if [[ ${1:-} == install ]]; then
  mkdir "$work/feed"
  cp "$apk" "$work/feed/"
  find bin -type f \( -name 'libopenssl[0-9]*.apk' -o -name 'libsqlite3-*.apk' \) -exec cp {} "$work/feed/" \;
  # The same package again with a higher release and another build id. All its
  # programs differ, but no command line does.
  run make package/kahaf-admin/clean
  sed -i 's/^PKG_RELEASE:=1$/PKG_RELEASE:=2\nTARGET_LDFLAGS+=-Wl,--build-id=0x6b61686166/' package/kahaf-admin/Makefile
  run make -j"$(nproc)" package/kahaf-admin/compile V=s
  apk=$(find bin -name 'kahaf-admin-*-r2.apk')
  mkdir "$work/later"
  staging_dir/host/bin/apk extract --allow-untrusted --destination "$work/later" "$apk"
  for program in "$payload"/usr/libexec/kahaf/*; do
    if cmp -s "$program" "$work/later/usr/libexec/kahaf/${program##*/}"; then echo "Not rebuilt: $program"; exit 1; fi
  done
  cp "$apk" "$work/feed/"
  # Rebuild the actual previous release from a separate pinned checkout.
  run make package/kahaf-admin/clean
  mv package/kahaf-admin "$work/current-source"
  bash "$repo/previous/openwrt/stage.sh" "$PWD/package/kahaf-admin"
  run make -j"$(nproc)" package/kahaf-admin/compile V=s
  cp bin/packages/aarch64_generic/base/kahaf-admin-0.5.0-r1.apk "$work/feed/"
  bash "$repo/openwrt/lab/install.sh" "$work/feed"
  exit 0
fi
root="$work/root"
mkdir -p "$root/lib" "$work/lab"
chmod 700 "$work/lab"
cp -L staging_dir/toolchain-*/lib/libc.so "$root/lib/ld-musl-aarch64.so.1"
ln -s ld-musl-aarch64.so.1 "$root/lib/libc.so"
for lib in libssl.so.3 libcrypto.so.3 libsqlite3.so.0 libz.so.1 libgcc_s.so.1; do
  path=$(find staging_dir/target-*/usr/lib staging_dir/toolchain-*/lib -name "$lib" -print -quit)
  if [[ -n "$path" ]]; then cp -L "$path" "$root/lib/"; fi
done
python3 "$repo/openwrt/smoke.py" "$binary" "$root" "$work/lab"
mkdir -m 700 "$work/service"
python3 "$repo/tests/service.py" "$work/service" qemu-aarch64 -L "$root" "$binary"
bash "$repo/openwrt/lab/run.sh" "$payload" "$root" "$work/lab/state"
# After every check above. The folder is temporary unless a person asked for it.
bash "$repo/openwrt/offer.sh" "$apk" "$PWD/staging_dir/host/bin/apk" "${OFFER_DIR:-$work/offer}"
# The whole image, only where it is asked for. It starts from this very package.
if [[ -n ${IMAGE_DIR:-} ]]; then
  bash "$repo/openwrt/image.sh" "$apk" "$work/$image" "$work/profiles.json" "$IMAGE_DIR"
fi
