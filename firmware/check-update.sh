#!/usr/bin/env bash
# Offline release-file comparison only. No board selection or installation.
set -euo pipefail
export LC_ALL=C
[[ $# == 3 ]] || exit 2
profile=$1
metadata=$2
candidate=$3
[[ $profile == cudy_wr3000s-v1 ]] || exit 1
for path in "$metadata" "$candidate"; do
    [[ -f $path && ! -L $path && -s $path ]] || exit 1
done
# Use a private copy so the parser consumes the bytes that were verified.
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
head -c 16777217 <"$metadata" >"$tmp/profiles"
[[ $(sha256sum <"$tmp/profiles") == '7777650dad424408da530c4702fd23e53fee8c24f5d95dbd2e1ba0d443b88724  -' ]]
digest=$(jq -er --arg p "$profile" --arg name "${candidate##*/}" '
    select(.target=="mediatek/filogic" and .arch_packages=="aarch64_cortex-a53"
      and .version_number=="25.12.6" and .version_code=="r33311-981c978eff")
    | .profiles[$p] | select(.supported_devices | index("cudy,wr3000s-v1") != null)
    | [.images[] | select(.type=="sysupgrade" and .name==$name)]
    | select(length==1) | .[0].sha256 | select(test("^[0-9a-f]{64}$"))' "$tmp/profiles")
[[ $(sha256sum <"$candidate") == "$digest  -" ]]
echo "Release bytes match the pinned reference. Device compatibility remains unverified."
