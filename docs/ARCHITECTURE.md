# Current native path
The [one-use enrollment process](../openwrt/ENROLLMENT.md) temporarily replaces the normal listener on an isolated management IP. A local launcher selects the operation and provides a private grant. The browser cannot arm recovery.
The [offline provisioner](../openwrt/INSTALL.md) prepares empty private state and an optional managed IP certificate. A separately signed temporary feed tests package selection inside a matching generic guest.
Private browser → dedicated C HTTPS process → shared panel adapter → private Unix socket → C service → read-only SQLite v2. The two procd services are opt-in. ubus is used for supervision in the lab. See [HTTPS](../openwrt/HTTPS.md).

# Proposed architecture
Local HTML/CSS/JS → authenticated local HTTP adapter → ubus → C service under procd → SQLite. UCI for router settings. Keep secrets out of customer-facing responses. Firmware built in CI, operation local.
Store customers, unique current MAC bindings, historic ownership intervals, append-only payment events with compensating reversals, notice cycles and daily usage aggregates. Version migrations and test rollback on a copy. Limit writes by batching counters. Confirm retention policy before automatic pruning.
Use kernel forwarding, nftables and tc for customer interfaces only. Reconcile intended and applied state after restarts. Test offload before trusting counters. Preserve personal/recovery routes on failures. A customer-side service failure must not silently grant access.
API design — authenticated read methods for status, customers, devices and usage. Separate authorized mutations for replace, pay, reverse, delete and network changes. Require validation, request IDs, stale-write checks, audit events and CSRF defenses. Scope public portal responses to the requesting client. No secrets or full account directory. Require a unique admin credential before enabling management.
