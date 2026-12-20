# Phase 2 — host billing library
Phase 1 merged in PR #1 (3817e6e). Frozen v7.3 and host C model are separate. Local model tests and 12,960 state/quote comparisons passed. Local ptrace prevents LeakSanitizer, so CI explicitly enables leak checks. Verify latest branch Actions before relying on a checkpoint.
Production persistence, HTTP API, OpenWrt service, UI wiring, actual MAC enforcement, lab tests and firmware remain pending.
Target observed in LuCI: Cudy WR3000S v1, mediatek/filogic, ARMv8, OpenWrt 25.12.6, kernel 6.12.112. Exact board identifier, flash layout, package ABI and recovery method still need verification. No router credentials, personal data or live configuration belong here.
