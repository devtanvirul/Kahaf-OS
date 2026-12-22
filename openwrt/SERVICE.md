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

The writer changes records only. It does not change firewall rules, queues, DHCP or the customer portal.

Backups are private directories beside billing.db: `backup-1` (newest) to `backup-3`, and `before-restore`. A new backup is verified before the oldest is removed. Restore needs a current impact review. It stages the copy, saves the live records, then replaces billing.db with one rename. An interrupted restore leaves either the old or the restored records, never a mix. Both operations check free space first. Copies stay on the router, so keep a separate private copy of the stopped store before first use. To roll back, set `main.billing` to 0 and reload both services.

## Traffic collector

Set `main.traffic` to 1 to count each registered device's traffic. It also needs `main.enabled`, `main.billing` and a `main.customer` interface that differs from `main.management` and is not `lo`. The option defaults to 0 and an upgrade never sets it. The service is `/etc/init.d/kahaf-traffic`. It needs `/usr/sbin/nft`, which firewall4 images include, and netdev ingress and egress hooks in the kernel. Without them it records nothing and logs the reason.

**Processes.** The program starts as root and splits. One process keeps only CAP_NET_ADMIN, runs as nobody and owns the nftables table. The other runs as the state owner with no capabilities, reads billing.db and writes usage.db. They exchange fixed-size records only. No shell is used.

**Table.** `table netdev kahaf_usage` is the only table it creates, changes or removes. It has one ingress and one egress chain on the customer interface, one pair of counters per device and the policy accept. It has no drop, reject, mark, NAT or redirect rule. A clean stop saves a final reading and removes the table. A stale table is removed at the next start.

**What is counted.** IP bytes, headers included and Ethernet headers excluded, matched by the registered MAC. Download is matched by destination MAC as packets leave toward the customer, so NAT and reused IP addresses cannot credit another customer. Traffic with the router's own addresses is excluded.
- Uploads that the firewall later blocks and downloads that a queue later drops are included.
- Packets merged by GRO or GSO count one header, so totals can be slightly below the wire size.
- Traffic bridged directly between customers, unregistered devices and hourly detail are not recorded.
- A spoofed MAC is credited to the device it imitates.
- `main.customer` must be the interface that holds the customer gateway address, for example the bridge or VLAN interface, not a bridge port.
- Customers behind another router appear as that router's MAC.

**Flow offloading.** Offloaded packets bypass the counters. If any nftables flowtable exists, recording stops and the panel says so. Turn off software and hardware flow offloading before use.

**Time.** Recording starts only after the clock is synchronized and the year is 2026 or later. Readings are saved every 300 seconds, at Dhaka midnight and when devices change, each in one transaction. A midnight reading that finishes more than one second late is discarded and a new epoch starts. A missing period is never estimated. Days with a first reading, restart, lost table, device replacement or missed midnight are marked Incomplete. Up to five minutes of traffic can be lost each time. Days without readings show as no records.

**Reports.** The billing panel opens usage.db read-only and shows collection status after sign-in. A missing, replaced, locked or unrecognized usage.db never stops billing. After the collector is killed, the status can remain current for up to 90 seconds.

**Restoring billing records.** usage.db is not part of billing backups. If a restored billing.db is older than the recorded device history, those devices are not recorded and the log names the first one. Restore the later billing records, or detach the device and add it again. No history is deleted.

**Rollback.** Set `main.traffic` to 0 and reload the service. The table is removed and usage.db is kept. If the program was killed, `nft delete table netdev kahaf_usage` removes a leftover table.

Run `bash tests/traffic_service.sh` for the unit and namespace tests. The installed-package check runs only in Actions. Neither test covers physical hardware, its offload engine or its real throughput.
