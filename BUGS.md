# Open verification items
- UI-01 Mobile visual checks pending. Run browser suite and inspect device, collection and receipt cards.
- HW-01 Hardware recovery and AP topology unverified. No live changes.
- NET-01 Client portal detection and offload accounting require physical testing.

For each issue add steps, expected/actual, severity, affected commit, fix and regression evidence.

- DB-01 Verify persistent mount, sync semantics, backup restore, space budget and power interruption on isolated hardware before release.
- REG-01 Retirement retains audit MACs and billing history. Define purge, attribution and retention before exposing deletion. No forwarding or hardware claims.
- AUTH-01 Host cooldown is worker-wide and volatile. Confirm lockout behavior, credential rotation and transport isolation before enabling a listener.
- HTTP-01 Host and disposable guest transports tested. Verify actual management interface, denied customer paths, recovery and certificate trust on isolated hardware before release.
- IPC-01 Supervisor PID checks guard only the local socket. Verify dedicated users, no portal access to state, trusted time and management interface boundaries on an isolated target.
- SETUP-01 Verify overlay no-replace rename, interrupted setup cleanup and real power loss. Management binding requires separate verified L3 interfaces. Shared bridges remain unsupported.
- SDK-01 Release tag and embedded revision differ. Verify tag SHA and include/version.mk independently. Real ABI, installed dependencies, persistent storage and recovery are pending.
- SVC-01 See openwrt/lab for supervised recovery with staged state. Physical package installation, crash-loop exhaustion, persistent storage and reboot on the target remain unverified. Host panel coverage is separate.
- LAB-01 The pinned ARM64 kernel rejects a gzip initrd. Pass raw newc to QEMU and require the guest readiness and stop markers in the SDK job.
- PANEL-01 Resolved in guest scope by PR #13. Direct CGI tests remain loopback-only. The dedicated TLS daemon calls shared handlers directly. Never expose CGI through LuCI or portal routes.
- TLS-01 Real IP assignment, trust enrollment, key rotation, time, shared-origin risks, resource budgets and interface changes remain unverified. Keep both flags off. Separate L3 links and trusted role configuration are prerequisites.
- LAB-02 CI blocker at d0344805dcf83be51c53b98d2374485f78de4218. Boot the pinned ARM64 guest with a PCI NIC on the minimal runner. QEMU looked for efi-virtio.rom before reaching PID 1. The lab already boots an explicit kernel, so disable the NIC option ROM. Regression at 2be9279 verifies both TAP paths, Chrome and KAHAF_LAB_PASS. Discard the guest and revert the lab to PR #12 to roll back.

- LAB-03 · CI blocker at 82fe6c56a22bda75949b615f08e2562b7cbab93b. Reproduce with bash openwrt/sdk.sh install in the matching SDK workflow. Host mkndx rejected unsigned local inputs before boot. Build a temporary signed index from only the just-built packages, keep the private signing key outside the VM and require guest signature checks. Require a negative test without the lab key. Revert the lab to PR #13 to remove it.
- TLS-02 · The offline helper does not enroll a real browser or establish trusted time. Validate enrollment, expiry, lost access, interrupted rotation and persistent storage before deployment. Do not overwrite unmanaged pairs.
- ARM-01 · The first [main run after PR #13](https://github.com/devtanvirul/Kahaf-OS/actions/runs/50651298524/job/156293230408) failed at tests/native.py login under ARM64 sanitizers. The identical rerun passed. Root cause unconfirmed. Keep the full native suite and investigate any recurrence without weakening authentication checks.
- LAB-04 · At 389d8ae the lab stopped both services before apk del. The package hooks then reported missing ubus services despite successful removal. Let the hooks stop live services and check both PIDs, listener, files, private hashes and socket after the respawn interval. Reproduce with the clean-install job. Discard the guest to roll back.
- HTTP-02 · At a90d320 a well-framed POST with a rejected Origin and separate TLS body record could reset the connection before HTTP 400 reached the client. Reproduce with the split request in openwrt/lab/browser.py. Read the bounded body before denying the request. No authorization check is relaxed. Repeat in both guest modes. Revert to PR #14 and discard temporary state to remove enrollment.
- ENROLL-01 · Production trust and grant delivery remain open. The isolated launcher must generate a new grant after interruption. Never reuse a code, expose a setup trigger on the login page or publish private lab inputs. Verify time, lost-access recovery, owner authentication, rate limits across launches and power-loss behavior separately.
- NET-09 Phase 09a uses disposable routed links. Verify established flow revocation, firewall reload, router input isolation and offload on isolated OpenWrt before deployment.
- LAB-09 First hosted IPv6 baseline timed out before filtering at 23cd69d. Let virtual links settle and retry cold baseline reachability only. A failed baseline must abort the run.
- NET-10 The 09b lab maps return traffic to dedicated customer links. Do not deploy this mapping on a shared AP. Real address churn and accelerated traffic remain open.
- NET-11 Shared-bridge checks use controlled lease handoff. Real assignment event ordering, duplicate IPs, stale neighbors and delayed revocation still need dedicated testing. Do not deploy lab rules.
- NET-12 The 09d reader assumes trusted complete IPv4 snapshots and synchronized time. Producer restart, delayed updates across boots, actual lease file ownership, DHCPv6 and SLAAC remain open.
- LAB-10 At c5b4dbf the monitor loss probe accepted traffic after five seconds. Numeric ubus respawn arguments did not establish a 12-second window. Use string arguments, read back the effective timeout and require no PID throughout the negative probe. Reproduce with the 09e suite.
- NET-13 The guest uses a trusted launcher, simulated clock readiness and private DHCP files. Stable publication, durable restart state, process identity and real IPv6 attribution remain open.
- NET-14 Producer metadata validation is scoped to an isolated boot. A complete-looking partial record set, reused metadata after cold boot and shared AP ownership need stronger source guarantees.
- NET-15 At 2754651 producer PID and start tick alone cannot distinguish boots. The lab checks the kernel boot ID against trusted launcher metadata. Reproduce by replaying three valid leases with the previous boot ID in the cold guest. Require denial even after relabeling that retired generation. A compromised launcher, on-device disk recovery and downstream IPv6 mapping remain outside this test.
- NET-16 The downstream lab observes one station and a trusted external DHCPv6/RA source. Verify competing identities, address turnover and revocation before forwarding. Guest ext4 process cuts do not establish physical flash power-loss behavior.
