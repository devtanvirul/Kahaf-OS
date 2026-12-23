# Task 04: target and recovery evidence intake

Use this worksheet to record an owner-provided, independently reviewed summary before any physical-target work. It is not a procedure for collecting data from a running router, an authorization to touch one, or a substitute for [Phase 11 target testing](PHASE11.md) and the [firmware release gates](../firmware/README.md). All fields start as **Not verified**.

Record a private case reference, the review date and the source type for each entry. Preserve the original evidence in owner-controlled storage. Only publish a redacted summary. Omit serial numbers, MAC and IP addresses, credentials, tokens, private keys, customer records, raw router logs and backup files. Do not publish private evidence links.

| Evidence | Record in the redacted summary | Status |
| --- | --- | --- |
| Target identity | Observed board ID and hardware revision; agreement between independent evidence sources. The product name or a downloaded stock image is not target evidence. | Not verified |
| Boot layout and capacity | Observed bootloader variant, partition map, raw flash and usable persistent storage; agreement with the supported profile. UI free space is not raw flash capacity. | Not verified |
| Software and package compatibility | Observed release, package architecture and kernel ABI; matching SDK and image profile. Hosted SDK evidence alone does not identify the installed target. | Not verified |
| Recovery and backup | Known-good recovery image and matching model-specific recovery method; owner privately confirms a usable backup and an independent management path. Record confirmation only. | Not verified |
| Bench and approval | Isolated spare target or approved downtime; exact planned action and explicit owner approval, including scope and stop conditions. This worksheet itself grants no approval. | Not verified |

Owner screenshot, 2026-12-22, web status page: model Cudy WR3000S v1, target mediatek/filogic, OpenWrt 25.12.6 r33311-981c978eff, kernel 6.12.112, 233.95 MiB memory of which 106.62 MiB available. This is one software-reported source. It does not verify the printed label, bootloader variant, flash size or partition map, so every row stays **Not verified**.

Owner statement, 2026-12-23: the printed label says WR3000S V1. This agrees with the status page. The board ID, bootloader variant, flash size and partition map are still open, so the rows stay **Not verified**. A status page screenshot of the same day shows 100 KiB used of 44.24 MiB disk space and 134.61 MiB of memory available, before any package. It is enough for stage A of [the hardware test](BENCH.md), which installs a package and flashes nothing.

## Decision

- **HOLD** if evidence is missing, conflicting, or no longer matches the intended target; also hold if recovery, independent management or exact approval is not confirmed. Record which row is missing, without publishing private evidence.
- **Ready for separately approved bench verification** only after all five rows are reviewed and consistent. This is not a hardware test pass and does not authorize an image build or release.
- Keep LAN4, the personal internet connection and all live networks unchanged. Do not install, flash, reset or change anything as part of this intake. Keep production controls disabled.

Once approved bench tests are done, record their measured results separately from CI and emulator evidence. Keep Task 04 and Phase 11 open until their evidence requirements are met; leave the Phase 12 image gate unchanged.
