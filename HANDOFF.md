# Resume prompt for Codex or Claude Code
Read AGENTS.md and the linked project documents. Confirm the branch, git status, latest commit and test results. Compare actual files with STATUS.md. Continue the first unblocked task in TASKS.md. Protect v7.3 and preserve prior changes. Work in a separate branch. Run tests, document gaps and leave a resumable checkpoint. No production deployment or network changes.

## Current checkpoint
Phase 3 merged via #3 at 3912a940137f36f554a82ee964355d5554496c25. Phase 4 branch phase-4/customers adds backend/registry.{c,h}, storage changes, tests/registry.c, CI and docs. Read backend/REGISTRY.md and STORAGE.md. Run bash tests/check.sh, bash tests/billing.sh and bash tests/storage.sh (includes registry). Check the PR comment and Actions on HEAD for hosted evidence. No deployment. Task 04 stays open.
Next independent task 07: authenticated local admin on host, read-only first. Define authorization boundaries, private customer/device listing with pagination and isolation tests. Verify unauthenticated, cross-customer, CSRF, expired sessions and database failures. Never expose customer records through the portal. Do not enable remote management. Confirm retention policy and authenticated actor attribution before destructive endpoints.
## Record at each handoff
Branch / last verified commit before this change / modified paths / commands and results / untested cases / outstanding decisions / next exact task. Report the new SHA to the owner after push. Unpushed cloud edits may be inaccessible to another session.

## Browser-only transfer
If the registry PR is open, use phase-4/customers as the starting point. Once merged, start from updated main. Read the PR discussion and latest Actions results. If a later work branch exists, use the last pushed branch and SHA supplied by the owner instead. Confirm your checkout contains this file. If access is read-only, say so before claiming any remote changes.

Copy this into the next chat:

> Continue Kahaf OS from the latest pushed checkpoint on the selected branch. Read CLAUDE.md, AGENTS.md, HANDOFF.md, STATUS.md, TASKS.md and BUGS.md. Report HEAD and current checks. Run bash tests/check.sh. Address any failing foundation checks first. Otherwise start the next unblocked task in a separate branch. Keep the approved emulator unchanged. Do not touch the live network or publish firmware. Before stopping, update the handoff, tests and status and report the pushed commit and PR link, or explicitly list unpushed changes.
