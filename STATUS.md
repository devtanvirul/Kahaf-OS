# Phase 5B — read-only host HTTPS
PR #4 merged at e4bbae1 and PR #5 at db604af. Phase 5B branch phase-5/https-reads. Local Node, GCC and HTTPS API checks passed including rotation and unchanged database. The local Chromium wrapper lacks its browser binary. Check the separate GitHub Chrome jobs on the latest commit for actual browser evidence. No live router, LAN or portal testing. Python is host-only.

## Phase 5A — authenticated reads
Branch phase-5/admin-reads builds on PR #4 (hosted run 50635907424 passed). Host auth and private customer/device read tests passed locally under GCC release and ASan/UBSan. Verify the latest Actions SHA. No HTTP adapter, credential storage, UI login or hardware benchmarks yet.

## Phase 4 — host customer and device registry
PR #3 merged at 3912a94. Task 06 host scope on phase-4/customers. Local Node baseline, GCC release and ASan/UBSan passed registry, storage, billing and 12,960 reference comparisons per build. Local SQLite 3.46.1 used temporary external API declarations because development headers were absent. Local leak checks disabled under ptrace. Verify hosted GCC/Clang with distribution headers, leak checks and Chrome on the latest SHA.
No live network enforcement, device discovery, traffic counters, AP/last-seen telemetry, firmware, real UI wiring or authenticated HTTP yet. Hardware reboot, power loss, backup restore and flash space remain unverified.
Target observed in LuCI: Cudy WR3000S v1, mediatek/filogic, ARMv8, OpenWrt 25.12.6, kernel 6.12.112. Exact board identifier, flash layout, package ABI and recovery method still need verification. No router credentials, personal data or live configuration belong here.
