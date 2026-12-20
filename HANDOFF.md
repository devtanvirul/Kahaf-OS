# Resume prompt for Codex or Claude Code
Read AGENTS.md and the linked project documents. Confirm the branch, git status, latest commit and test results. Compare actual files with STATUS.md. Continue the first unblocked task in TASKS.md. Protect v7.3 and preserve prior changes. Work in a separate branch. Run tests, document gaps and leave a resumable checkpoint. No production deployment or network changes.

## Current checkpoint
PR #7 merged at 387d1fdc81eaef2cbfe35607186140ade97895e0. Branch phase-5/private-setup adds native/bootstrap.c, management socket, isolated first-setup UI, tests and CI. Read native/SETUP.md and native/README.md. Run bash tests/check.sh, bash tests/browser.sh, bash tests/billing.sh, bash tests/storage.sh, bash tests/admin.sh, bash tests/native.sh and bash tests/https.sh. Verify management-isolation on the latest hosted SHA. The namespace job is for disposable CI only. No live deployment.
Next task 07c.2b: verify board, SDK, recovery and topology evidence under 04 before target work. Keep first setup independent of ordinary startup. Verify overlay semantics, trusted certificate and time source, least privilege, interface changes, customer portal separation and management-only reachability. Leave LAN4, downstream router and personal network unchanged. No unaudited mutation routes.
## Record at each handoff
Branch / last verified commit before this change / modified paths / commands and results / untested cases / outstanding decisions / next exact task. Report the new SHA to the owner after push. Unpushed cloud edits may be inaccessible to another session.

## Browser-only transfer
If the first setup PR is open, use phase-5/private-setup as the starting point. Once merged, start from updated main. Read the PR discussion and latest Actions results. If a later work branch exists, use the last pushed branch and SHA supplied by the owner instead. Confirm your checkout contains this file. If access is read-only, say so before claiming any remote changes.

Copy this into the next chat:

> Continue Kahaf OS from the latest pushed checkpoint on the selected branch. Read CLAUDE.md, AGENTS.md, HANDOFF.md, STATUS.md, TASKS.md and BUGS.md. Report HEAD and current checks. Run bash tests/check.sh. Address any failing foundation checks first. Otherwise start the next unblocked task in a separate branch. Keep the approved emulator unchanged. Do not touch the live network or publish firmware. Before stopping, update the handoff, tests and status and report the pushed commit and PR link, or explicitly list unpushed changes.
