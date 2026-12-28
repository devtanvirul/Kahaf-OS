#!/usr/bin/env bash
# Prints the path of the one finished APK here, only if every signature in it
# is of the owner's key (signer.txt). Used before a release and by the checks.
set -euo pipefail
cd "$(dirname "$0")"
apks=(*.apk)
[[ ${#apks[@]} == 1 && ${apks[0]} =~ ^kahaf-app-[0-9]+\.[0-9]+\.[0-9]+\.apk$ ]] || { echo "Not one finished APK" >&2; exit 1; }
tools=$(ls -d "${ANDROID_HOME:?folder of the Android SDK}"/build-tools/* | sort -V | tail -1)
# Version 36 writes "Signer #1 certificate", version 37 "V3.0 Signer: certificate".
signers=$("$tools/apksigner" verify --min-sdk-version 29 --print-certs "${apks[0]}" |
    sed -n 's/^.*certificate SHA-256 digest: //p' | sort -u)
[[ $signers == "$(<signer.txt)" ]] || { echo "Another signature, by $tools" >&2; exit 1; }
echo "$PWD/${apks[0]}"
