#!/usr/bin/env bash
# Builds the Kahaf image for one router model and checks it. Runs inside the
# SDK folder of openwrt/sdk.sh, in a disposable directory. Writes to no router
# and publishes nothing.
# Usage: image.sh PACKAGE OFFICIAL_IMAGE PROFILES_JSON NEW_FOLDER
set -euo pipefail
export LC_ALL=C
trap 'echo "image.sh: line $LINENO failed: $BASH_COMMAND" >&2' ERR
package=$(realpath "$1") official=$(realpath "$2") profiles=$(realpath "$3") out=$4
repo=$(cd "$(dirname "$0")/.." && pwd)
sdk=$PWD
name=$(basename "$package" .apk)
[[ "$name" =~ ^kahaf-admin-[0-9]+\.[0-9]+\.[0-9]+-r[0-9]+$ ]]
# The layout that the kernel log of the owner's router shows. The other layout
# of this model needs a changed bootloader and has a different file.
profile=cudy_wr3000s-v1
work=$(mktemp -d)
trap 'sudo rm -rf "$work"' EXIT
mkdir "$out"
out=$(realpath "$out")
cd "$work"
release=https://downloads.openwrt.org/releases/25.12.6/targets/mediatek/filogic
builder=openwrt-imagebuilder-25.12.6-mediatek-filogic.Linux-x86_64.tar.zst
pin=8ce0da1e2fb3d0454ebeb1e3df5705f2145e09ffe6f00d5077c18369719daf83
if [[ -n ${BUILDER_ARCHIVE:-} && -f "$BUILDER_ARCHIVE" ]]; then
  cp "$BUILDER_ARCHIVE" "$builder"
else
  bash "$repo/openwrt/fetch.sh" "$release/$builder" "$builder" 25
fi
echo "$pin  $builder" | sha256sum -c -
if [[ -n ${BUILDER_ARCHIVE:-} ]]; then cp "$builder" "$BUILDER_ARCHIVE"; fi
mkdir builder
tar --zstd -xf "$builder" --strip-components=1 -C builder
rm "$builder"
# Packages of OpenWrt are taken with a valid signature only.
grep -qx 'CONFIG_SIGNATURE_CHECK=y' builder/.config

# The same as the official image with LuCI, the parts Kahaf OS needs, and the
# two optional ones: ZeroTier for the panel from outside, and fair sharing.
wanted="luci luci-ssl luci-app-attendedsysupgrade owut kahaf-admin zerotier tc-tiny kmod-sched-core"
cp "$package" builder/packages/
cd builder
# The packages come from the server of OpenWrt, one connection each. When one
# breaks off, begin again. Every try checks all signatures.
for try in 1 2 3; do
  rm -rf "$work/bin"
  if make image PROFILE="$profile" PACKAGES="$wanted" EXTRA_IMAGE_NAME=kahaf BIN_DIR="$work/bin" >"$work/log" 2>&1; then break; fi
  tail -60 "$work/log"
  if [[ $try == 3 ]] || ! grep -q 'wget: exited with error' "$work/log"; then exit 1; fi
  sleep 60
done
make -s manifest PROFILE="$profile" PACKAGES="$wanted" >"$work/manifest" 2>"$work/log" || { tail -40 "$work/log"; exit 1; }
cd ..
ls -l bin
mapfile -t images < <(find bin -name '*sysupgrade*')
[[ ${#images[@]} == 1 ]]
image=${images[0]}
[[ $(basename "$image") =~ ^openwrt-25\.12\.6.*-mediatek-filogic-cudy_wr3000s-v1-squashfs-sysupgrade\.bin$ ]]
if [[ "$image" == *ubootmod* ]]; then exit 1; fi

echo "Comparing with the official image of this release"
fwtool=$(find builder/staging_dir "$sdk/staging_dir" -name fwtool -type f -perm -u+x | head -1)
"$fwtool" -i ours.json "$image"
"$fwtool" -i theirs.json "$official"
jq -S . ours.json
# The router accepts a file by these details. They must be the official ones.
cmp <(jq -S 'del(.version.dist,.version.revision)' ours.json) <(jq -S 'del(.version.dist,.version.revision)' theirs.json)
jq -e '.supported_devices|index("cudy,wr3000s-v1")!=null' ours.json
jq -e '.version.version=="25.12.6" and .version.revision=="r33311-981c978eff" and .version.target=="mediatek/filogic" and .version.board=="cudy_wr3000s-v1"' ours.json
jq -e '.profiles["cudy_wr3000s-v1"]!=null' "$profiles"
mkdir ours theirs
tar -xf "$image" -C ours
tar -xf "$official" -C theirs
cmp <(cd ours && find . | sort) <(cd theirs && find . | sort)
inside=sysupgrade-cudy_wr3000s-v1
cmp "ours/$inside/CONTROL" "theirs/$inside/CONTROL"
# Kernel and device tree, and so the flash map, are the official bytes.
cmp "ours/$inside/kernel" "theirs/$inside/kernel"
echo "PASS same kernel, device tree, model check and file layout as the official image"
stat -c '%n %s' "ours/$inside/root" "theirs/$inside/root"
# The flash area for kernel, programs and settings is 64 MiB. Leave most of it.
(( $(stat -c %s "ours/$inside/root") + $(stat -c %s "ours/$inside/kernel") < 24 * 1024 * 1024 ))

sudo unsquashfs -q -n -d rootfs "ours/$inside/root" >/dev/null
sudo unsquashfs -q -n -d stock "theirs/$inside/root" >/dev/null
list() { sudo find "$1" \( -type f -o -type l \) -printf '%P\n' | sort; }
list rootfs >ours.files
list stock >theirs.files
echo "Files that only this image has:"
comm -23 ours.files theirs.files | grep -v '^lib/apk/' || true
echo "Files that are missing:"
comm -13 ours.files theirs.files | tee missing.files
# Later fixes of OpenWrt can rename a file of LuCI or raise the version in the
# name of a library, but nothing else may be gone.
gone=0
while read -r one; do
  case "$one" in
    www/*|usr/share/*|lib/apk/*) continue ;;
    usr/lib/lib*.so.*)
      plain=${one%%.so.*}
      if grep -q "^${plain//./\\.}\.so\." ours.files; then echo "Newer version: $(grep "^${plain//./\\.}\.so\." ours.files | tr '\n' ' ')"; continue; fi ;;
  esac
  echo "Missing: $one, of: $(sudo grep -rlx "/$one" stock/lib/apk/packages/ | xargs -r -n1 basename | tr '\n' ' ')"
  gone=1
done <missing.files
[[ $gone == 0 ]]
echo "Files that differ:"
comm -12 ours.files theirs.files | while read -r one; do
  if [[ ! -L "stock/$one" ]] && ! sudo cmp -s "rootfs/$one" "stock/$one"; then echo "$one"; fi
done | tee changed.files
for one in etc/passwd etc/group etc/shadow etc/config/uhttpd etc/init.d/uhttpd; do
  sudo diff -U0 "stock/$one" "rootfs/$one" || true
done
sudo cat rootfs/lib/apk/db/installed >ours.db
sudo cat stock/lib/apk/db/installed >theirs.db
python3 -I "$repo/openwrt/image_files.py" ours.db theirs.db changed.files
# The very programs that sdk.sh checked.
mkdir payload
"$sdk/staging_dir/host/bin/apk" extract --allow-untrusted --destination payload "$package"
(cd payload; find . -type f) | while read -r one; do sudo cmp "payload/$one" "rootfs/$one"; done
for key in enabled https remote billing portal traffic policy control network; do
  sudo grep -Eq "^[[:space:]]*option $key '0'\$" rootfs/etc/config/kahaf
done
sudo test ! -e rootfs/etc/kahaf
sudo test ! -e rootfs/etc/kahaf-zerotier
sudo grep -Eq "^[[:space:]]*option enabled 0\$" rootfs/etc/config/zerotier
# No key, password or record, and no lock on the owner's own first password.
if sudo grep -rlI 'PRIVATE KEY-----' rootfs/etc rootfs/usr/share/kahaf rootfs/root; then exit 1; fi
# OpenWrt has a file with this ending itself: the radio rules of each country.
if sudo find rootfs \( -name '*.key' -o -name '*.db' -o -name '*.verifier' \) -printf '%P\n' | grep -vx 'lib/firmware/regulatory\.db'; then exit 1; fi
sudo grep -q '^root::' rootfs/etc/shadow
cmp <(cd stock && sudo find etc/apk/keys -type f | sort) <(cd rootfs && sudo find etc/apk/keys -type f | sort)
echo "PASS image content: Kahaf OS switched off, no secrets, the official drivers and start files"

cc=$(find "$sdk"/staging_dir/toolchain-*/bin -name 'aarch64*-gcc' | head -1)
STAGING_DIR="$sdk/staging_dir" "$cc" -Os "$repo/openwrt/lab/probe.c" -o probe
sudo bash "$repo/openwrt/lab/image.sh" "$work/rootfs" "$work/probe"

final=kahaf-os-${name#kahaf-admin-}-cudy_wr3000s-v1-sysupgrade.bin
cp "$image" "$out/$final"
cp manifest "$out/packages.txt"
cat >"$out/README.txt" <<EOF
Kahaf OS ${name#kahaf-admin-} with OpenWrt 25.12.6 r33311-981c978eff.

ONLY for a Cudy WR3000S V1 that already runs OpenWrt 25.12 and shows the model
"Cudy WR3000S v1" in LuCI, without "(OpenWrt U-Boot layout)". For no other
model, and not for a router with the original software of Cudy.

The image starts in an emulator, with and without kept settings. It has not
been written to a real router yet. Follow docs/IMAGE.md of the repository.
EOF
(cd "$out"; sha256sum "$final" packages.txt README.txt >SHA256SUMS)
chmod 755 "$out"
chmod 644 "$out"/*
ls -l "$out"
cat "$out/SHA256SUMS"
echo "PASS image for the Cudy WR3000S V1, built and checked"
