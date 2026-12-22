# Native administration
See [private enrollment](../openwrt/ENROLLMENT.md) for the short-lived setup and recovery process. The new browser-recover worker command validates the existing database before rotating a verifier.

The [package lifecycle lab](../openwrt/INSTALL.md) now exercises the native
bootstrap and explicit offline TLS commands in a clean guest. The existing
worker protocol is unchanged. TLS key creation and rotation remain offline. Only the temporary listener can request bootstrap or guarded password recovery.

## Phase 5C · Linux read worker

This C11 process is the first native boundary for local administration. It opens an existing Kahaf v2 database read-only and reuses the C admin, billing and registry code. It has no bind, listen, DNS, DHCP, Wi-Fi or firewall operations. The reference HTTPS supervisor in host/ is still Python and runs only on loopback. There is no OpenWrt service, package, customer portal or device image in this change.

See [first setup and management socket](SETUP.md) for the Phase 5C.2 lab extension.

## Run on a disposable Linux host

Build with `bash host/build.sh` using GCC or Clang, SQLite development files and libcrypto. Run `bash tests/native.sh` for optimized and ASan/UBSan tests and `bash tests/https.sh` for the complete browser path (see host/README.md). Test builds replace the local binary. Rebuild normally before manual lab evaluation. CI includes a separate ARM64 Linux job. It does not use the board SDK or verify OpenWrt ABI compatibility.

## Trust boundary

A trusted supervisor creates an unnamed AF_UNIX SOCK_SEQPACKET socketpair and spawns native/kahaf-admin serve DIRECTORY with one connected endpoint on stdin. The supervisor must keep the other end private, serialize request/reply pairs, set the business timezone (host uses Asia/Dhaka), close on timeout and never pass the endpoint to a portal. The worker verifies SO_PEERCRED against its parent and checks SCM_CREDENTIALS for each message. An unexpected sender terminates the worker without returning data. An authenticated session and CSRF token are both required after login. The worker chooses the monotonic time and billing date. Never accept a caller-supplied clock or network role.

This guards the IPC path. It cannot protect against a compromised supervisor, root, a local actor able to read the private state, or a frontend that relays customer traffic. A production portal needs a separate UID, no state-directory access, no inherited descriptors and no generic admin proxy. Management traffic must arrive on verified management interfaces only. No physical isolation or router recovery has been tested.

## Protocol v1

After successful startup the worker sends the two ASCII bytes K1. Each request is one record of at most 258 bytes. The first byte is 1 and the second byte selects the operation. Integers are unsigned big-endian 8-byte fields limited to signed 64-bit range. Tickets contain 32 session bytes and 32 CSRF bytes. Do not log records.

| Op | Input after prefix | Successful payload after status |
| --- | --- | --- |
| 1 Login | Password bytes, no NUL | 64-byte ticket |
| 2 Logout | Ticket | Empty |
| 3 Next customer | Ticket, cursor | ID, device count, cap, fee, end day, billing state, then zero-padded name (129 bytes) and phone (33 bytes) |
| 4 Next device | Ticket, owner ID, cursor | Device ID and 12 uppercase MAC bytes |
| 42 Router status | Ticket | 11 numbers, model (64 bytes), release (48 bytes) |
| 43 Interfaces | Ticket | Management, customer and WAN rows: name (16), link state (1), received and sent bytes |
| 44 Account totals | Ticket | Total, active, grace, expired, free, blocked, registered devices |

Operations 42 to 44 are read-only and shared with the billing writer. See status.h. A number with all bits set and an empty text field mean unavailable, never zero. Device names come only from the optional last three service arguments.

Reply status is a single byte. Values 0 through 5 mean success, end, forbidden, throttled, invalid request and unavailable. Only success carries payload. Start cursors at zero. Check the complete response length before use. End-of-stream closes the service and invalidates its session.

## Offline credentials and rollback

Use a trusted private terminal and a 0700 lab directory. See host/README.md for init, rotate and recover. The worker and offline commands take the same nonblocking .lock. Offline mode accepts a private stdin pipe only. Directory ownership is the authority for resetting credentials. Init refuses overwrite. Rotate expects an existing 48-byte verifier. Recover can replace a missing or damaged verifier and must never be exposed on HTTP. All three use a 0600 temporary file, fsync, atomic rename and directory fsync. An I/O failure after rename requires checking which credential works before retrying. Never commit the directory or real data. No billing records are migrated. To revert, stop the supervisor and worker, then restore the Phase 5B host code and rebuild it. The verifier format is unchanged.
