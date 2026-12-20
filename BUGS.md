# Open verification items
- UI-01 Mobile visual checks pending. Run browser suite and inspect device, collection and receipt cards.
- HW-01 Hardware recovery and AP topology unverified. No live changes.
- NET-01 Client portal detection and offload accounting require physical testing.

For each issue add steps, expected/actual, severity, affected commit, fix and regression evidence.

- DB-01 Verify persistent mount, sync semantics, backup restore, space budget and power interruption on isolated hardware before release.
- REG-01 Retirement retains audit MACs and billing history. Define purge, attribution and retention before exposing deletion. No forwarding or hardware claims.
- AUTH-01 Host cooldown is worker-wide and volatile. Confirm lockout behavior, credential rotation and transport isolation before enabling a listener.
- HTTP-01 Host-only transport. Verify actual management interface, denied customer paths, recovery and certificate trust on isolated hardware before release.
- IPC-01 Supervisor PID checks guard only the local socket. Verify dedicated users, no portal access to state, trusted time and management interface boundaries on an isolated target.
- SETUP-01 Verify overlay no-replace rename, interrupted setup cleanup and real power loss. Management binding requires separate verified L3 interfaces. Shared bridges remain unsupported.
- SDK-01 Release tag and embedded revision differ. Verify tag SHA and include/version.mk independently. Real ABI, installed dependencies, persistent storage and recovery are pending.
- SVC-01 Verify real procd supervision, dedicated account, state permissions and volatile runtime creation on isolated OpenWrt. Captured init calls do not establish these.
