# Resume prompt for Codex or Claude Code
Read AGENTS.md and the linked project documents. Confirm the branch, git status, latest commit and test results. Compare actual files with STATUS.md. Continue the first unblocked task in TASKS.md. Protect v7.3 and preserve prior changes. Work in a separate branch. Run tests, document gaps and leave a resumable checkpoint. No production deployment or network changes.

## Current checkpoint
Phase 2 merged via #2 at fc1d367. Phase 3 branch phase-3/sqlite adds backend/storage.{c,h}, tests/storage.{c,sh}, CI and docs. Read backend/STORAGE.md. Run bash tests/check.sh, bash tests/billing.sh and bash tests/storage.sh. See STATUS.md and verify Actions for this HEAD. Keep task 04 open. Next independent task 06: design stable customer/device IDs and MAC replacement audit in a transactional schema v2. Test migration from populated v1, failure rollback, duplicate MACs, concurrent updates, replay and preserved receipts. Keep billing IDs immutable. No live integration.
## Record at each handoff
Branch / last verified commit before this change / modified paths / commands and results / untested cases / outstanding decisions / next exact task. Report the new SHA to the owner after push. Unpushed cloud edits may be inaccessible to another session.

## Browser-only transfer
If the storage PR is open, use phase-3/sqlite as the starting point. Once merged, start from updated main. Read the PR discussion and latest Actions results. If a later work branch exists, use the last pushed branch and SHA supplied by the owner instead. Confirm your checkout contains this file. If access is read-only, say so before claiming any remote changes.

Copy this into the next chat:

> Continue Kahaf OS from the latest pushed checkpoint on the selected branch. Read CLAUDE.md, AGENTS.md, HANDOFF.md, STATUS.md, TASKS.md and BUGS.md. Report HEAD and current checks. Run bash tests/check.sh. Address any failing foundation checks first. Otherwise start the next unblocked task in a separate branch. Keep the approved emulator unchanged. Do not touch the live network or publish firmware. Before stopping, update the handoff, tests and status and report the pushed commit and PR link, or explicitly list unpushed changes.
