# Resume prompt for Codex or Claude Code
Read AGENTS.md and the linked project documents. Confirm the branch, git status, latest commit and test results. Compare actual files with STATUS.md. Continue the first unblocked task in TASKS.md. Protect v7.3 and preserve prior changes. Work in a separate branch. Run tests, document gaps and leave a resumable checkpoint. No production deployment or network changes.

## Current checkpoint
PRs #4 and #5 merged. Phase 5B branch phase-5/https-reads starts at main db604afb4804011ef7e7fcba3222ca1d7cc050c3. Read host/README.md, backend/ADMIN.md and backend/REGISTRY.md. Host adapter, HTTPS tests, workflow and docs only. Run bash tests/check.sh, bash tests/browser.sh, bash tests/billing.sh, bash tests/storage.sh, bash tests/admin.sh and bash tests/https.sh. Verify hosted results for latest SHA and PR conversation. No deployment.
Next task 07c: design target-native local adapter boundaries and isolated test setup, retaining the Python harness as a host reference. Verify model, recovery and management path under task 04 before hardware work. Keep mutation routes and remote access disabled. Never forward loopback to a LAN or expose the directory to the portal.
## Record at each handoff
Branch / last verified commit before this change / modified paths / commands and results / untested cases / outstanding decisions / next exact task. Report the new SHA to the owner after push. Unpushed cloud edits may be inaccessible to another session.

## Browser-only transfer
If the HTTPS PR is open, use phase-5/https-reads as the starting point. Once merged, start from updated main. Read the PR discussion and latest Actions results. If a later work branch exists, use the last pushed branch and SHA supplied by the owner instead. Confirm your checkout contains this file. If access is read-only, say so before claiming any remote changes.

Copy this into the next chat:

> Continue Kahaf OS from the latest pushed checkpoint on the selected branch. Read CLAUDE.md, AGENTS.md, HANDOFF.md, STATUS.md, TASKS.md and BUGS.md. Report HEAD and current checks. Run bash tests/check.sh. Address any failing foundation checks first. Otherwise start the next unblocked task in a separate branch. Keep the approved emulator unchanged. Do not touch the live network or publish firmware. Before stopping, update the handoff, tests and status and report the pushed commit and PR link, or explicitly list unpushed changes.
