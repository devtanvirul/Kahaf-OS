# Resume prompt for Codex or Claude Code
Read AGENTS.md and the linked project documents. Confirm the branch, git status, latest commit and test results. Compare actual files with STATUS.md. Continue the first unblocked task in TASKS.md. Protect v7.3 and preserve prior changes. Work in a separate branch. Run tests, document gaps and leave a resumable checkpoint. No production deployment or network changes.

## Current checkpoint
PR #8 merged at 4c185ba7e6856ddb778ab5abedfcf8d0ad00c6b5. Branch phase-5/openwrt-sdk adds openwrt/, SDK CI and a Linux no-replace rename portability change. See openwrt/README.md and firmware/README.md. Check latest PR discussion, both workflows and the exact SHA before relying on any result. Run bash tests/check.sh and bash tests/{billing,storage,admin,native,https,browser}.sh individually. Use bash openwrt/sdk.sh only on a disposable Linux build host.
Keep task 04 open. Verify board ID, boot layout, package architecture, installed dependencies, SDK, recovery and topology before hardware work. Next independent design step is the production supervisor boundary. Preserve LAN4, credentials and customer data. No live installation, network changes or firmware publishing.
## Record at each handoff
Branch / last verified commit before this change / modified paths / commands and results / untested cases / outstanding decisions / next exact task. Report the new SHA to the owner after push. Unpushed cloud edits may be inaccessible to another session.

## Browser-only transfer
If the SDK PR is open, use phase-5/openwrt-sdk as the starting point. Once merged, start from updated main. Read the PR discussion and latest Actions results. If a later work branch exists, use the last pushed branch and SHA supplied by the owner instead. Confirm your checkout contains this file. If access is read-only, say so before claiming any remote changes.

Copy this into the next chat:

> Continue Kahaf OS from the latest pushed checkpoint on the selected branch. Read CLAUDE.md, AGENTS.md, HANDOFF.md, STATUS.md, TASKS.md and BUGS.md. Report HEAD and current checks. Run bash tests/check.sh. Address any failing foundation checks first. Otherwise start the next unblocked task in a separate branch. Keep the approved emulator unchanged. Do not touch the live network or publish firmware. Before stopping, update the handoff, tests and status and report the pushed commit and PR link, or explicitly list unpushed changes.
