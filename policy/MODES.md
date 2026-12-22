# Guarded mode control

The controller is a private native API. It does not install a service, expose an HTTP route or authorize a router deployment. Only the disposable namespace supplies a queue and portal driver so far.

Use one worker under state_lock in a private persistent directory. On explicit first provisioning call mode_open(true). The separate policy-mode.db starts at Kahaf revision 0. Reopen with false and refuse missing, incompatible, linked or insecure state. Never reinitialize after error. Do not copy an active SQLite file without its journal. Keep billing, customer evidence, usage and session state out of this store.

Start with customer traffic guarded. Reconcile the last committed mode via mode_recover before accepting changes. On failed open keep the guard. Each mode_read and mode_change requires the worker's Admin, real Ticket and trusted monotonic seconds. Read a revision and submit exactly that revision with the requested mode. Serialize all operations under the worker lock. Reject stale, unchanged and invalid targets. Never deserialize a driver, clock, state path or Admin from a request.

The driver must hold only customer paths, survive controller exit, install and verify from fresh bindings and release atomically. Keep the management and personal paths separate. Never release on an incomplete installation. MODE_ROLLED_BACK means restoration of the previous generation succeeded. MODE_RECOVERY_REQUIRED means stop processing, preserve the hold, close the connection and reopen under the same lock. If storage failed, do not guess whether COMMIT succeeded. Reconcile the durable selection with mode_recover before a fresh authenticated read. Never retry an old write blindly.

The hosted driver uses a fixed sequence of acknowledgments between a non-root controller and the namespace fixture. It exercises queue suspension, direct portal isolation and guarded rollback. It is not a production OpenWrt firewall implementation. Production still needs a supervised adapter, verified overlay and recovery, authenticated panel integration and independent target approval.
