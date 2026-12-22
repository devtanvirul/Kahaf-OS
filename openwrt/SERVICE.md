# Opt-in procd service · 0.2.0

Stage only on an isolated lab system after the target and recovery checks in firmware/README.md. No automatic device update is part of CI.

## Package contract
The APK includes the C binary at /usr/libexec/kahaf/admin, /etc/init.d/kahaf and /etc/config/kahaf. The package declares a dedicated kahaf user and group. OpenWrt may enable the init hook during installation. The UCI service section main defaults to enabled=0 and the init script registers no running instance by default. An upgrade retaining enabled=1 may start the service. The script has no network commands or dependencies on LAN4.

When explicitly enabled, procd should run a single foreground process as kahaf:kahaf with core dumps off, TZ=BDT-6, respawn parameters 3600 5 3 and a five-second termination timeout. It requires previously provisioned private /etc/kahaf/state owned by this account. No init path creates credentials or a blank database. The root init hook can create /var/run/kahaf-admin in volatile storage. The worker refuses root, shared runtime directories, unsafe socket targets and duplicate instances. A wrong runtime owner causes startup failure. Do not grant extra privileges to make it start.

## Local protocol
The service subcommand accepts absolute state and runtime paths. It uses a mode 0600 AF_UNIX SOCK_SEQPACKET socket named control.sock inside the private runtime directory. It has no IP listener. The peer must have the same effective user and group at connection time. Keep both identities exclusive to the trusted admin components. Do not share descriptors, credentials or directory access with a customer portal. One request and one reply per connection. No startup banner. Use the v1 records from native/README.md. Sessions are in memory across connections, expire on restart and require login plus CSRF for reads. An idle connection times out after one second. No state mutation, setup or password recovery endpoint is available on this socket.

The original serve mode uses a socketpair with its exact parent. The separate [host panel](../host/README.md) now also supports the service interface. See [dedicated native HTTPS](HTTPS.md) for the optional second process.

## Supervision lab
Run bash openwrt/sdk.sh on the disposable Actions runner with the workflow prerequisites. The final step adds the extracted Filogic payload and synthetic state to a checksum-pinned generic ARM64 OpenWrt 25.12.6 ramdisk. QEMU has two isolated TAP links and no persistent drive. A custom guest PID 1 launches ubusd and procd in standalone mode, with the account prepared from package metadata. This bypasses normal boot and apk installation.
The guest checks the default gate and enables the service once. It matches the ubus PID and account against a responding socket peer before SIGKILL. Require a different responsive PID under the same supervisor, denied unauthenticated reads, explicit stop without respawn and identical billing.db hash. Look for KAHAF_AUTO_RESPAWN and KAHAF_LAB_PASS. The SDK job drives Chrome through the guest. The https regression job also uses a separate Linux fixture. Neither test exercises a Cudy boot. Discard the VM and revert the lab changes to roll back.

## Validation and rollback
Run bash tests/native.sh on an unprivileged Linux machine supporting Unix sockets. It runs tests/service.py in release and sanitizer builds with synthetic state, then a shell test of the init contract using captured procd calls. The SDK job extracts the locally built unsigned package into an empty directory and checks payload files before QEMU execution. No installation or changes to target trust settings occur. Verify results on the latest Actions run.

Before hardware work verify the dedicated account, trusted persistent storage, actual procd status, restart limits, power loss, CPU/RAM and port isolation. Verify a private backup, uninstall and restore on isolated hardware. Stop the service before credential recovery, package removal or rollback. Preserve billing.db and admin.verifier privately. Reverting to 0.1.0 removes service support and retains the existing v2 data format. No device rollback is needed for a CI-only checkout.

## Billing writer · 0.7.0

Set `main.billing` to 1 to replace the read-only worker and listener with `billing` and `httpsd-billing`. `main.enabled` and `main.https` are still required. The option defaults to 0 and an upgrade never sets it. Both workers take the same state lock and socket, so only one can run. The writer refuses a missing or foreign store and never creates one. On first start it adds the rate, note and portal tables to billing.db.

It accepts customer, device, plan, rate, payment and portal text changes. Each change is reviewed, then confirmed with a single-use value tied to the session. If the store fails or is replaced, the writer answers unavailable and exits. procd restarts it within its normal limits. Enrollment and password recovery stay in the read-only listener.

This service writes records only. It does not change firewall rules, queues, DHCP or the customer portal.

Backups are private directories beside billing.db: `backup-1` (newest) to `backup-3`, and `before-restore`. A new backup is verified before the oldest is removed. Restore needs a current impact review. It stages the copy, saves the live records, then replaces billing.db with one rename. An interrupted restore leaves either the old or the restored records, never a mix. Both operations check free space first. Copies stay on the router, so download one regularly. To roll back, set `main.billing` to 0 and reload both services.

### Off-router copy
A signed-in admin can download any stored copy as one file, protected by a passphrase of 12 or more characters. The file holds billing.db only, never the admin verifier, TLS keys or settings. policy/archive.h documents the format: scrypt (N=32768, r=8, p=3, 32 MB while deriving) and AES-256-GCM over numbered 4 KB parts. The router never stores or logs the passphrase and cannot recover it. The limit is 16 MB of records.

An import is decrypted part by part into a private staging directory. SQLite opens it only after every part is authenticated. It then passes the same checks as a local backup and becomes the separate copy `imported`. Replacing an earlier import needs a tick box, and the earlier copy stays until the new one passes. Live records change only through the normal impact review and restore. One transfer runs at a time. It ends on failure, sign-out, a new sign-in or 60 idle seconds, and a restart removes its staging files.

### Clock rule
The writer refuses new records until a time service has set the router clock since boot. Reads, backups, downloads and restore keep working. The panel shows a notice.
- The signal is the kernel status from adjtimex. BusyBox ntpd sets STA_PLL on its first correction within 0.125 s. It leaves maxerror untouched, so the kernel raises STA_UNSYNC again within a second. STA_UNSYNC alone would therefore block a healthy router. STA_PLL stays until reboot.
- Decision: a later internet outage does not stop the owner. The clock keeps running with a small drift, while refused payments would be a real loss. After a reboot without internet, writes wait for the time service. A time set by hand or from LuCI is not enough.
- A date earlier than the newest ledger, audit or rate date is refused for every account. If records carry a wrong future date, restore a backup from before that mistake.

## Customer portal

`/usr/libexec/kahaf/portal` shows Bengali billing notices over plain HTTP. It has its own init script, `kahaf-portal`, and starts only when `main.enabled`, `main.billing` and `main.portal` are all 1. The last one defaults to 0. Set these options in `main`:

- `customer` is the customer interface. It must differ from `management` and cannot be `lo`.
- `customer_address` is the router's private IPv4 address on that interface. The network must be a /24.
- `portal_port` defaults to 8080. Ports below 1024 are refused, because the service has no privileges.
- `portal_leases` defaults to `/tmp/dhcp.leases`.

The listener is bound to that one device and address. A visitor is identified by the peer address of the connection, the kernel neighbour entry for it and the matching dnsmasq lease. All three must agree. Nothing in the request is used as identity. Everybody else gets the same neutral page. The page also stays neutral until an NTP source has set the clock since boot. `/etc/hotplug.d/ntp/90-kahaf` records that event, so the first page can take about ten minutes after the gate is opened.

A customer in the grace period can press বুঝেছি once. The service then writes one row to billing.db in a short transaction. It holds `.guard` in the state directory while it writes, and a restore holds the same lock while it replaces the file. If the lock is not free, the customer is asked to try again.

The service does not block or allow internet access. It adds no firewall rule, redirect or DNS record, and phones will not open the page by themselves. The traffic is not encrypted. If the customer firewall zone rejects input, the owner has to allow the chosen port. To roll back, set `main.portal` to 0 and reload `kahaf-portal`.
