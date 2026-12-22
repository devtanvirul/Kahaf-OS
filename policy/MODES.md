# Guarded mode control

The controller is a private native API. It does not install a service, expose an HTTP route or authorize a router deployment. Only the disposable namespace supplies a queue and portal driver so far.

Use one worker under state_lock in a private persistent directory. On explicit first provisioning call mode_open(true). The separate policy-mode.db starts at Kahaf revision 0. Reopen with false and refuse missing, incompatible, linked or insecure state. Never reinitialize after error. Do not copy an active SQLite file without its journal. Keep billing, customer evidence, usage and session state out of this store.

Start with customer traffic guarded. Reconcile the last committed mode via mode_recover before accepting changes. On failed open keep the guard. Each mode_read and mode_change requires the worker's Admin, real Ticket and trusted monotonic seconds. Read a revision and submit exactly that revision with the requested mode. Serialize all operations under the worker lock. Reject stale, unchanged and invalid targets. Never deserialize a driver, clock, state path or Admin from a request.

The driver must hold only customer paths, survive controller exit, install and verify from fresh bindings and release atomically. Keep the management and personal paths separate. Never release on an incomplete installation. MODE_ROLLED_BACK means restoration of the previous generation succeeded. MODE_RECOVERY_REQUIRED means stop processing, preserve the hold, close the connection and reopen under the same lock. If storage failed, do not guess whether COMMIT succeeded. Reconcile the durable selection with mode_recover before a fresh authenticated read. Never retry an old write blindly.

The hosted driver uses a fixed sequence of acknowledgments between a non-root controller and the namespace fixture. It exercises queue suspension, direct portal isolation and guarded rollback. It is not a production OpenWrt firewall implementation. Production still needs a supervised adapter, verified overlay and recovery, authenticated panel integration and independent target approval.

## Private socket

mode_serve requires an existing verifier, private mode store, separate private runtime directory, single non-root service identity and a trusted customer guard. No production executable or listener is installed. The host test driver uses files to check ordering and interruption. It does not implement a firewall.

Each Unix SOCK_SEQPACKET request starts with version 1 and an operation byte. Login (1) takes 12 to 256 non-NUL password bytes. Read (2) and logout (4) take exactly the 64-byte session and CSRF pair. Change (3) additionally takes the expected revision as eight unsigned big-endian bytes up to INT64_MAX and one mode byte (0 Kahaf, 1 OpenWrt). Never log payloads. Only a trusted local adapter should hold the ticket.

Status 0 is success. Login returns a ticket and read returns revision then mode after that byte. Other responses have only the status byte. Status 1 denies, 2 requires refresh, 3 means rollback completed and 4 requires operator reconciliation. A worker detecting lost file privacy, replacement or unverifiable state revokes its session and requests a hold. It stays unavailable until restarted. The supervisor must independently ensure a hold across startup, unexpected death and driver failure. Reopen and read after uncertain results. A failed release can follow a successful commit.

## Isolated English mode panel

Run bash tests/policy/report_service.sh --browser on the disposable Linux browser runner. The dedicated PANEL_MODE_LAB build serves only sign-in, sign-out, a saved selection read and a revision-checked change. The origin is a temporary loopback HTTPS port. Use a private runtime and separate mode credential. The production listener never selects this build. The lab driver records installation and rollback in temporary files. No packet policy or firmware is changed.

A successful response must be followed by an authenticated read of the exact next revision. A stale request refreshes the selection. A failed installation must restore the previous revision. If the worker becomes unavailable, do not resubmit the change. Restart under the guard, sign in and check the durable selection. The browser stores no credentials in local storage. Run the 360px test with real worker authentication, cookie flags, CSRF rejection, rollback, interrupted session, sign-out and return to Kahaf. Revert the isolated build, adapter conditionals and test hook together for rollback. The SQLite schema is unchanged.

## HTTPS and the isolated packet driver

Run bash tests/policy.sh in the customer-policy runner. After the prior interruption and missing-pair tests, mode_serve reconciles the same private SQLite selection through the pipe driver. A certificate-verified HTTPS client authenticates with a dedicated mode secret and observes revision 2. The next two changes must advance to 3 and 4. A repeated old request must not invoke installation. The namespace parent accepts only the expected step names and performs all nftables and tc mutations inside its disposable network.

Require both queue trees absent in OpenWrt mode, portal closure, protected management and personal paths, dual-stack customer reachability and unauthorized address denial. Revalidate every enrolled pair before restoring both HTB roots, release the portal and forwarding hold together, then check the existing live portal and both rate measurements. This test exercises the actual worker, HTTPS adapter, queues and packets but is separate from the ARM64 procd lifecycle guest. Keep both tests. Revert the added namespace phase and its build hook together for rollback.
