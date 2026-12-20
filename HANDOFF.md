# Resume prompt for Codex or Claude Code
Read AGENTS.md and the linked project documents. Confirm the branch, git status, latest commit and test results. Compare actual files with STATUS.md. Continue the first unblocked task in TASKS.md. Protect v7.3 and preserve prior changes. Work in a separate branch. Run tests, document gaps and leave a resumable checkpoint. No production deployment or network changes.

## Current checkpoint
PR #6 merged. Branch phase-5/native-admin starts at main d064d3cb4a982a9aff7f3a3aa412d45b49a18bbb. Phase 5C first slice replaces the in-process bridge with native/ plus host/worker.py. See native/README.md, host/README.md and backend/ADMIN.md. Run bash tests/check.sh, bash tests/browser.sh, bash tests/billing.sh, bash tests/storage.sh, bash tests/admin.sh, bash tests/native.sh and bash tests/https.sh in order. Check Actions and the latest PR comment at HEAD.
Next task 07c.2: design target transport and private first setup on an isolated test system. Check task 04 before any hardware work. Verify peer identity, time source, TLS, service privileges, portal isolation, management-only interface and recovery. Preserve LAN4. No deployment or remote access. Do not publish account mutation endpoints before audit and authorization tests.
## Record at each handoff
Branch / last verified commit before this change / modified paths / commands and results / untested cases / outstanding decisions / next exact task. Report the new SHA to the owner after push. Unpushed cloud edits may be inaccessible to another session.

## Browser-only transfer
If the native worker PR is open, use phase-5/native-admin as the starting point. Once merged, start from updated main. Read the PR discussion and latest Actions results. If a later work branch exists, use the last pushed branch and SHA supplied by the owner instead. Confirm your checkout contains this file. If access is read-only, say so before claiming any remote changes.

Copy this into the next chat:

> Continue Kahaf OS from the latest pushed checkpoint on the selected branch. Read CLAUDE.md, AGENTS.md, HANDOFF.md, STATUS.md, TASKS.md and BUGS.md. Report HEAD and current checks. Run bash tests/check.sh. Address any failing foundation checks first. Otherwise start the next unblocked task in a separate branch. Keep the approved emulator unchanged. Do not touch the live network or publish firmware. Before stopping, update the handoff, tests and status and report the pushed commit and PR link, or explicitly list unpushed changes.
