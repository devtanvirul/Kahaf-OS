# Resume prompt for Codex or Claude Code
Read AGENTS.md and the linked project documents. Confirm the branch, git status, latest commit and test results. Compare actual files with STATUS.md. Continue the first unblocked task in TASKS.md. Protect v7.3 and preserve prior changes. Work in a separate branch. Run tests, document gaps and leave a resumable checkpoint. No production deployment or network changes.

## Current checkpoint
PR #9 merged at ce697e8d969b84be97373f49ec80f489faa4e60a. Branch phase-5/procd-service adds native/service.c, service lifecycle tests, APK init and UCI files and SDK payload checks. See openwrt/SERVICE.md, openwrt/README.md, native/README.md and firmware/README.md. Run bash tests/check.sh, tests/browser.sh, tests/billing.sh, tests/storage.sh, tests/admin.sh, tests/native.sh and tests/https.sh individually with bash. Use bash openwrt/sdk.sh on a disposable Linux build host only. Verify latest hosted job logs and PR discussion.
Next task 08a.2: prove real procd supervision and user provisioning in an isolated OpenWrt environment. Integrate a trusted management-only frontend with the local service. Keep physical testing gated by task 04. Preserve LAN4 and personal internet. Never publish real state or credentials.
## Record at each handoff
Branch / last verified commit before this change / modified paths / commands and results / untested cases / outstanding decisions / next exact task. Report the new SHA to the owner after push. Unpushed cloud edits may be inaccessible to another session.

## Browser-only transfer
If the service PR is open, use phase-5/procd-service as the starting point. Once merged, start from updated main. Read the PR discussion and latest Actions results. If a later work branch exists, use the last pushed branch and SHA supplied by the owner instead. Confirm your checkout contains this file. If access is read-only, say so before claiming any remote changes.

Copy this into the next chat:

> Continue Kahaf OS from the latest pushed checkpoint on the selected branch. Read CLAUDE.md, AGENTS.md, HANDOFF.md, STATUS.md, TASKS.md and BUGS.md. Report HEAD and current checks. Run bash tests/check.sh. Address any failing foundation checks first. Otherwise start the next unblocked task in a separate branch. Keep the approved emulator unchanged. Do not touch the live network or publish firmware. Before stopping, update the handoff, tests and status and report the pushed commit and PR link, or explicitly list unpushed changes.
