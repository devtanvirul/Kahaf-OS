# Resume prompt for Codex or Claude Code
Read AGENTS.md and the linked project documents. Confirm the branch, git status, latest commit and test results. Compare actual files with STATUS.md. Continue the first unblocked task in TASKS.md. Protect v7.3 and preserve prior changes. Work in a separate branch. Run tests, document gaps and leave a resumable checkpoint. No production deployment or network changes.

## Current checkpoint
Phase 5A branch phase-5/admin-reads builds on phase-4/customers (d278f1d48723996aba3a6871c4999260c3eb3b40, PR #4). Changes in backend/admin.{h,c}, tests/admin.{c,sh}, CI and docs. Read backend/ADMIN.md, REGISTRY.md and STORAGE.md. Run bash tests/check.sh, bash tests/billing.sh, bash tests/storage.sh and bash tests/admin.sh. Check latest hosted run and review base branch before merge. Keep task 04 open.
Next task 07b: design private provisioning, rotation and a local read-only HTTP adapter, with browser, transport, interface and portal isolation tests. No deployment. Do not expose the customer directory to the portal or log tokens. Confirm retention rules and audit identities before administrative mutations.
## Record at each handoff
Branch / last verified commit before this change / modified paths / commands and results / untested cases / outstanding decisions / next exact task. Report the new SHA to the owner after push. Unpushed cloud edits may be inaccessible to another session.

## Browser-only transfer
If the admin reads PR is open, use phase-5/admin-reads as the starting point. Once merged, start from updated main. Read the PR discussion and latest Actions results. If a later work branch exists, use the last pushed branch and SHA supplied by the owner instead. Confirm your checkout contains this file. If access is read-only, say so before claiming any remote changes.

Copy this into the next chat:

> Continue Kahaf OS from the latest pushed checkpoint on the selected branch. Read CLAUDE.md, AGENTS.md, HANDOFF.md, STATUS.md, TASKS.md and BUGS.md. Report HEAD and current checks. Run bash tests/check.sh. Address any failing foundation checks first. Otherwise start the next unblocked task in a separate branch. Keep the approved emulator unchanged. Do not touch the live network or publish firmware. Before stopping, update the handoff, tests and status and report the pushed commit and PR link, or explicitly list unpushed changes.
