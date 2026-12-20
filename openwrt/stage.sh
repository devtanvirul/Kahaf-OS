#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
target=${1:?absolute new package directory}
[[ "$target" == /* ]]
mkdir "$target"
mkdir -p "$target"/src/{backend,native}
cp openwrt/kahaf-admin/Makefile "$target/"
cp backend/*.{c,h} "$target/src/backend/"
cp native/{bootstrap.c,identity.c,credentials.c,credentials.h,service.c,service.h,worker.c} "$target/src/native/"
cp -R openwrt/kahaf-admin/files "$target/"
mkdir -p "$target/src/panel"
cp native/management.{c,h} native/panel/{adapter.c,panel.h,https.c,enroll.c,enroll.h,enroll.html,enroll.js} host/index.html host/style.css "$target/src/panel/"
cat native/panel/transport.js host/app.js > "$target/src/panel/app.js"
