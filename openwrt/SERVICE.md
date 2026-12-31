# Opt-in procd service · 0.2.0

Stage only on an isolated lab system after the target and recovery checks in firmware/README.md. No automatic device update is part of CI.

## Package contract
The APK includes the C binary at /usr/libexec/kahaf/admin, /etc/init.d/kahaf and /etc/config/kahaf. The package declares a dedicated kahaf user and group. OpenWrt may enable the init hook during installation. The UCI service section main defaults to enabled=0 and the init script registers no running instance by default. An upgrade retaining enabled=1 may start the service. The script has no network commands or dependencies on LAN4.

Each of the six init scripts names its program as a procd `file`. procd restarts a service when the content of that file changes, so a new package replaces the running programs even if no command line changes. Without this the old ones ran on until the next restart of the router. Expect a short interruption of the panel and of access enforcement during an upgrade.

When explicitly enabled, procd should run a single foreground process as kahaf:kahaf with core dumps off, TZ=BDT-6, respawn parameters 60 5 5 and a five-second termination timeout. It requires previously provisioned private /etc/kahaf/state owned by this account. No init path creates credentials or a blank database. The root init hook can create /var/run/kahaf-admin in volatile storage. The worker refuses root, shared runtime directories, unsafe socket targets and duplicate instances. A wrong runtime owner causes startup failure. Do not grant extra privileges to make it start.

## Local protocol
The service subcommand accepts absolute state and runtime paths. It uses a mode 0600 AF_UNIX SOCK_SEQPACKET socket named control.sock inside the private runtime directory. It has no IP listener. The peer must have the same effective user and group at connection time. Keep both identities exclusive to the trusted admin components. Do not share descriptors, credentials or directory access with a customer portal. One request and one reply per connection. No startup banner. Use the v1 records from native/README.md. Sessions are in memory across connections, expire on restart and require login plus CSRF for reads. An idle connection times out after one second. No state mutation, setup or password recovery endpoint is available on this socket.

The original serve mode uses a socketpair with its exact parent. The separate [host panel](../host/README.md) now also supports the service interface. See [dedicated native HTTPS](HTTPS.md) for the optional second process.

## Supervision lab
Run bash openwrt/sdk.sh on the disposable Actions runner with the workflow prerequisites. The final step adds the extracted Filogic payload and synthetic state to a checksum-pinned generic ARM64 OpenWrt 25.12.6 ramdisk. QEMU has two isolated TAP links and no persistent drive. A custom guest PID 1 launches ubusd and procd in standalone mode, with the account prepared from package metadata. This bypasses normal boot and apk installation.
The guest checks the default gate and enables the service once. It matches the ubus PID and account against a responding socket peer before SIGKILL. Require a different responsive PID under the same supervisor, denied unauthenticated reads, explicit stop without respawn and identical billing.db hash. Look for KAHAF_AUTO_RESPAWN and KAHAF_LAB_PASS. The SDK job drives Chrome through the guest. The https regression job also uses a separate Linux fixture. Neither test exercises a Cudy boot. Discard the VM and revert the lab changes to roll back.

## Validation and rollback
Run bash tests/native.sh on an unprivileged Linux machine supporting Unix sockets. It runs tests/service.py in release and sanitizer builds with synthetic state, then a shell test of the init contract using captured procd calls. The SDK job extracts the locally built unsigned package into an empty directory and checks payload files before QEMU execution. No installation or changes to target trust settings occur. Verify results on the latest Actions run.

Before hardware work verify the dedicated account, trusted persistent storage, actual procd status, restart limits, power loss, CPU/RAM and port isolation. Verify a private backup, uninstall and restore on isolated hardware. Stop the service before credential recovery, package removal or rollback. Preserve billing.db and admin.verifier privately. Reverting to 0.1.0 removes service support and retains the existing v2 data format. No device rollback is needed for a CI-only checkout.

## Billing writer

Set `main.billing` to 1 to replace the read-only worker and listener with `billing` and `httpsd-billing`. `main.enabled` and `main.https` are still required. The option defaults to 0 and an upgrade never sets it. Both workers take the same state lock and socket, so only one can run. The writer refuses a missing or foreign store and never creates one. On first start it adds the rate, note and portal tables to billing.db.

It accepts customer, device, plan, rate, payment and portal text changes. Each change is reviewed, then confirmed with a single-use value tied to the session. If the store fails or is replaced, the writer answers unavailable and exits. procd restarts it within its normal limits. Enrollment and password recovery stay in the read-only listener.

The writer changes records only. It does not change firewall rules, queues, DHCP or the customer portal. Access is enforced only by the separate service under Access enforcement below.

Backups are private directories beside billing.db: `backup-1` (newest) to `backup-3`, `before-restore`, and `daily-1` (newest) and `daily-2`, which the router makes by itself once a day. A new backup is verified before the oldest is removed. Restore needs a current impact review. It stages the copy, saves the live records, then replaces billing.db with one rename. An interrupted restore leaves either the old or the restored records, never a mix. Both operations check free space first. Copies stay on the router, so download one regularly. To roll back, set `main.billing` to 0 and reload both services.

A backup made in LuCI contains the files of /etc/kahaf but not its folders. After a restore they belong to root. The start of the service runs `/usr/libexec/rpcd/kahaf repair`, which gives the folders and files back to the account and closes them for others. It follows no link and skips files with a second name.

A panel program that cannot start writes "Not started:" and the reason to the system log, in LuCI under Status, System Log. The texts are fixed and hold no name, path or secret. "Not started yet:" means that the panel waits for a network and starts by itself, see [HTTPS.md](HTTPS.md).

### Deleting records
Deleting a receipt and reversing a payment are different operations.
- **Reversal** (billing history) takes the payment back. It changes the balance and dates and adds a new history entry.
- **Deletion** (payment history) removes the amount, months, method and reference of a receipt. Balance, dates and access stay. The ledger row remains as "Receipt deleted" with its number and date, because revisions, corrections and restore need an unbroken sequence. Collected totals fall by the deleted amount.

Select up to 50 receipts, or delete by date for one customer or all, up to 500 at a time. The newest entry of an open account is left out if it can still be corrected or reversed. A deleted correction takes the versions it replaced with it.

"Delete customer" closes the account, and "Select customers" closes up to 50 in one transaction after one backup, through the existing retire step: name, phone and device addresses are removed. The number, receipts, speed settings, change log (with earlier device addresses) and traffic totals stay. Numbers are never reused. Removing these rows completely is not offered. It would let a new customer inherit the number and its traffic history.

Each deletion needs a review and a single-use confirmation within 60 seconds. The writer checks the records and backups again and saves a verified backup, then deletes in one transaction. It skips the new backup if `backup-1` already holds the exact live records. If all three slots are full, the review names the date of the oldest copy that will be removed. If a backup or the change cannot be saved, nothing is deleted. To undo, restore `backup-1`, which also takes back everything recorded later. Backups and downloaded files still contain the deleted details. No table changes, so older backups remain restorable.

### Off-router copy
A signed-in admin can download any stored copy as one file, protected by a passphrase of 12 or more characters. The file holds billing.db only, never the admin verifier, TLS keys or settings. policy/archive.h documents the format: scrypt (N=32768, r=8, p=3, 32 MB while deriving) and AES-256-GCM over numbered 4 KB parts. The router never stores or logs the passphrase and cannot recover it. The limit is 16 MB of records.

An import is decrypted part by part into a private staging directory. SQLite opens it only after every part is authenticated. It then passes the same checks as a local backup and becomes the separate copy `imported`. Replacing an earlier import needs a tick box, and the earlier copy stays until the new one passes. Live records change only through the normal impact review and restore. One transfer runs at a time. It ends on failure, sign-out, a new sign-in or 60 idle seconds, and a restart removes its staging files.

### Clock rule
The writer refuses new records until a time service has set the router clock since boot. Reads, backups, downloads and restore keep working. The panel shows a notice.
- The signal is the kernel status from adjtimex. BusyBox ntpd sets STA_PLL on its first correction within 0.125 s. It leaves maxerror untouched, so the kernel raises STA_UNSYNC again within a second. STA_UNSYNC alone would therefore block a healthy router. STA_PLL stays until reboot.
- Decision: a later internet outage does not stop the owner. The clock keeps running with a small drift, while refused payments would be a real loss. After a reboot without internet, writes wait for the time service. A time set by hand or from LuCI is not enough.
- A date earlier than the newest ledger, audit or rate date is refused for every account. If records carry a wrong future date, restore a backup from before that mistake.

## Theme
Both packaged panels offer System, Light and Dark in the header. The choice is stored only in the browser (`kahaf.theme`), never on the router. `/theme.js` runs before the page is drawn and the Content-Security-Policy is unchanged. Enrollment pages follow the device setting.

## Customer portal

`/usr/libexec/kahaf/portal` shows Bengali billing notices over plain HTTP. It has its own init script, `kahaf-portal`, and starts only when `main.enabled`, `main.billing` and `main.portal` are all 1. The last one defaults to 0. Set these options in `main`:

- `customer` is the customer interface. It must differ from `management` and cannot be `lo`.
- `customer_address` is the router's private IPv4 address on that interface. Before 0.31.0 the network had to be a /24.
- `portal_port` defaults to 8080. Ports below 1024 are refused, because the service has no privileges.
- `portal_leases` defaults to `/tmp/dhcp.leases`.

The listener is bound to that one device and address. A visitor is identified by the peer address of the connection, and the kernel neighbour entry for it, which names the MAC address that answers there. If dnsmasq has leased that address to another device, or its file is damaged, nothing is shown. No lease at all is no obstacle: a router of a customer can have a fixed address, and the file is empty after a restart. Nothing in the request is used as identity. A device that passes this but is not registered sees the owner's texts for new devices and the support phone, a blocked customer sees fixed words and the same phone, both without a bill. That page also shows the device's own MAC address, as the kernel knows it. Everybody else gets the same neutral page. The page also stays neutral until a time service has set the clock since boot. The same clock rule applies as for the writer.

A customer in the grace period can press বুঝেছি on each visit. The first time for a bill the service writes one row to billing.db in a short transaction. It holds `.guard` in the state directory while it writes, and a restore holds the same lock while it replaces the file. If the lock is not free, the customer is asked to try again.

The service does not block or allow internet access and adds no rule itself. A request for another site gets a short answer that points to the notice page and shows nothing else.

**Guest codes.** While a customer with fee 0 has a code, the page for a device that is not registered links to `/guest`. The posted code registers the device for that customer, up to the device limit, and leads to `/welcome`. The device is the one that the kernel and the lease table know, never one named in the request. Five wrong codes in ten minutes for one device and 60 for all are the limit. The counters are in memory and start again with the service. The code travels over plain HTTP on the customer network, so somebody who watches that network can read it: it is a convenience up to the device limit, not a password.

**Opening by itself.** With `main.policy` on as well, access enforcement leads plain web requests (IPv4, TCP port 80) of blocked devices to this page. Phones make such a request when they join a network, so most of them offer to open the page. Encrypted pages cannot be led anywhere and just fail to load. Customers in good standing are never led to the page, those in the grace period only for a moment after they join, see [REMINDER](../docs/REMINDER.md). Then `/` counts down and goes on to `/done`, `/bill` stays, and a request that is no connection check gets a 307 to its own address. An unregistered device sees that its internet is not active yet, with the support phone. The traffic is not encrypted. If the customer firewall zone rejects input, the owner has to allow the chosen port. To roll back, set `main.portal` to 0 and reload `kahaf-portal`.

## Other address servers

`main.ports` is on by default (1), together with `main.enabled`, `main.billing` and `main.customer`. In plain OpenWrt mode it is off. The service is `/etc/init.d/kahaf-ports`. It keeps other routers from giving out addresses on the customer network, without which some devices get for example 192.168.0.x and no internet.

**Why at the ports.** An answer of another router goes from one port of the bridge to the next. It never reaches the firewall or the rules on `main.customer`. So `table netdev kahaf_ports` has one ingress chain on every port of the customer bridge, and needs no further kernel module.

**What is dropped when it comes in from a port.** DHCP answers (UDP to port 68), DHCPv6 answers (UDP 547 to 546), IPv6 router advertisements, and ARP that claims an address of this router on that network. Nothing else, and no customer or plan plays a role. Frames with a VLAN tag are not read.

**Sockets.** Sockets of one switch exchange frames in hardware, where no rule sees them. So cabled ports of this bridge are set to `isolated`: they reach this router, the internet and the Wi-Fi, but not each other. A clean stop undoes that. Two customers on two sockets can no longer reach each other directly.

**Force.** The DHCP pools of the customer network get `force` 1, if the owner has not set it either way, no other change of the DHCP settings waits, and the panel has no unconfirmed change. Without it OpenWrt gives out no address on that network if another server answers while dnsmasq starts.

**Answers at once.** The dnsmasq section gets `noping` 1 under the same conditions. Otherwise dnsmasq pings each new address for three seconds and answers nobody else meanwhile. An access point that asks then hears nothing, and some of them (TP-Link calls it Smart DHCP) start a server of their own until they hear an answer. The setting holds for every pool of this router. A device that finds its new address in use declines it and gets another one. For addresses that are typed into a device take 10.66.0.2 to 10.66.0.19, outside the pool. To keep the ping, set `noping` 0: it is never overwritten.

**Watch only.** If this router has no active DHCP pool there, somebody wants another server. Then nothing is dropped and no socket is separated, and the panel says so.

**Processes.** One process runs as nobody with only CAP_NET_ADMIN, looks for new ports every two seconds and checks the table every ten. The other runs as the state owner without capabilities and writes `ports.state` in the runtime directory: up to eight devices of the last 24 hours, with MAC address, address and port. Overview and Devices show them.

**Limits.** Devices behind the other router itself, or on a switch or access point together with it, get its answers without passing here. Turn off its DHCP server, use access point mode, or use its WAN socket. An access point that starts before this router, for example after a power cut, can give out its own addresses until it hears the first answer. A device that has a wrong address keeps it until it asks again, for example after its Wi-Fi was off and on.

**Addresses after a restart.** dnsmasq keeps its leases in `/tmp/dhcp.leases`. The second process copies the IPv4 rows to `addresses` in the state directory: five minutes at the latest after a device came or left, every three hours at most without that, and at a clean stop. `/etc/init.d/kahaf-addresses` puts them back at 18, before dnsmasq at 19, only while the router starts and only if the file is empty. Each address then stays with its device for at least twelve hours. Without this a device behind an access point, which does not notice the restart, shares its address with a new one.

Rollback: `uci set kahaf.main.ports=0; uci commit kahaf; reload_config`. That removes the table and joins the sockets again.

## Traffic collector

Set `main.traffic` to 1 to count each registered device's traffic. It also needs `main.enabled`, `main.billing` and a `main.customer` interface that differs from `main.management` and is not `lo`. The option defaults to 0 and an upgrade never sets it. The service is `/etc/init.d/kahaf-traffic`. It needs `/usr/sbin/nft`, which firewall4 images include, and netdev ingress and egress hooks in the kernel. Without them it records nothing and logs the reason.

**Processes.** The program starts as root and splits. One process keeps only CAP_NET_ADMIN, runs as nobody and owns the nftables table. The other runs as the state owner with no capabilities, reads billing.db and writes usage.db. They exchange fixed-size records only. No shell is used.

**Table.** `table netdev kahaf_usage` is the only table it creates, changes or removes. It has one ingress and one egress chain on the customer interface, one pair of counters per device and the policy accept. It has no drop, reject, mark, NAT or redirect rule. A clean stop saves a final reading and removes the table. A stale table is removed at the next start.

**What is counted.** IP bytes, headers included and Ethernet headers excluded, matched by the registered MAC. Download is matched by destination MAC as packets leave toward the customer, so NAT and reused IP addresses cannot credit another customer. Traffic with the router's own addresses is excluded.
- Uploads that the firewall later blocks and downloads that a queue later drops are included.
- Packets merged by GRO or GSO count one header, so totals can be slightly below the wire size.
- Traffic bridged directly between customers and unregistered devices are not recorded.
- A spoofed MAC is credited to the device it imitates.
- `main.customer` must be the interface that holds the customer gateway address, for example the bridge or VLAN interface, not a bridge port.
- Customers behind another router appear as that router's MAC.

**Flow offloading.** Offloaded packets bypass the counters. If any nftables flowtable exists, recording stops and the panel says so. Turn off software and hardware flow offloading before use.

**Time.** Recording starts only when the clock rule above is met and the year is 2026 or later. Readings are saved every 300 seconds, at Dhaka midnight and when devices change, each in one transaction. A midnight reading that finishes more than one second late is discarded and a new epoch starts. A missing period is never estimated. Days with a first reading, restart, lost table, device replacement or missed midnight are marked Incomplete. Up to five minutes of traffic can be lost each time. Days without readings show as no records.

**Reports.** The billing panel opens usage.db read-only and shows collection status after sign-in. A missing, replaced, locked or unrecognized usage.db never stops billing. After the collector is killed, the status can remain current for up to 90 seconds.

**Parts of the day.** The collector also adds up each customer's bytes in two-hour parts, Dhaka time, with one extra reading at the exact end of each part. They are kept in memory and saved to `hours.db` about every half hour, at the end of a part and on a clean stop. A crash or a power cut loses at most that detail, never the totals in usage.db. Parts older than eight days are removed. If the file is damaged or foreign, it is left alone, the log says so once and the charts show the daily total. It is safe to delete `hours.db` while the service is stopped. Devices have no parts of their own, only customers.

**Restoring billing records.** usage.db is not part of billing backups. If a restored billing.db is older than the recorded device history, those devices are not recorded and the log names the first one. Restore the later billing records, or detach the device and add it again. No history is deleted.

**Rollback.** Set `main.traffic` to 0 and reload the service. The table is removed and usage.db is kept. If the program was killed, `nft delete table netdev kahaf_usage` removes a leftover table.

Run `bash tests/traffic_service.sh` for the unit and namespace tests. The installed-package check runs only in Actions. Neither test covers physical hardware, its offload engine or its real throughput.

### Live speeds
The line is the device in `main.wan`. When that is empty it is the device of the default IPv4 route in `/proc/net/route`, never `main.management`, `main.customer` or a ZeroTier device. The panel shows the speed of the line, of customers and of devices from the same counters, see [RIDGE](../docs/RIDGE.md). The collector reads them only while the file `live.want` in the runtime directory is fresh, at the interval in it, and writes `live.state` there, which is memory. Settings are in `/etc/kahaf/state/monitor.conf`: seconds between readings (1 to 300), seconds of graph (30 to 3600, at least 5 and at most 1200 readings) and switches. A missing or damaged file means 3 seconds, 5 minutes and everything on. Delete it to return to that. Accounting does not use any of this.

## Devices on the customer network

The billing panel lists what the router sees on `main.customer`. The billing process reads the kernel neighbour table and `/tmp/dhcp.leases` when the page is opened. It sends nothing to the network and needs no extra privilege. Names come from the devices and prove nothing. Online means confirmed by the kernel within about the last minute. A phone with a private or random MAC address is marked, because the address may change after it is registered. At most 512 devices are listed.

The billing process also reads the kernel table once a minute and remembers when each address was last confirmed, for up to 1024 devices. This stays in memory: nothing is written to flash, and a restart forgets it. Registered devices that are away are listed with that time and with the last day of counted data within about three months, if collection runs. A quiet device can look older than it is, because the kernel confirms an address only when it is used.

## Access enforcement

Set `main.policy` to 1 to let only registered customers in good standing use the internet. It also needs `main.enabled`, `main.billing` and a `main.customer` interface that differs from `main.management` and is not `lo`. The option defaults to 0 and an upgrade never sets it. The service is `/etc/init.d/kahaf-policy`. The same gate enforces speed limits.

**Before turning it on.** Every device on the customer interface that is not registered loses internet at once. That includes access points and routers there, and every device if nothing is registered. Register them first, and turn off software and hardware flow offloading.

**Rule.** `registry_access` decides, as for the panel. Active, free and grace pass. Blocked, expired and unregistered devices do not. Dates change at Dhaka midnight. A change in billing.db takes effect within about 3 seconds, also on connections that already exist.

**Processes.** As with the collector, one process keeps only CAP_NET_ADMIN, runs as nobody and owns the table. The other runs as the state owner without capabilities and reads billing.db. It sends device numbers and MAC addresses only.

**Table.** `table netdev kahaf_policy` holds a set of allowed MAC addresses, one ingress and one egress chain on the customer interface. IP packets pass if the customer MAC is in the set or the router itself is the other end. Upload is matched by source MAC and download by destination MAC, so both directions and both IP versions stop together. Broadcast, multicast, ARP and frames of another VLAN always pass. A tag with VLAN ID 0 only gives a priority, so the usual rules apply, and a second tag inside is refused. There is no mark or NAT, and other interfaces and tables are not touched. Priority -10 runs before the collector, so blocked packets are not counted. Accept ends only this chain, so fw4 still applies.

**Notice page.** When `main.portal` is on and `main.customer_address` is set, the same table rewrites port 80 requests of blocked devices to that address and `portal_port`, and gives the replies the address that the device asked for. The rewrite happens before routing, so such a packet can only reach the router. Without the router owning that address the rule is left out. Plain DNS questions (IPv4, UDP port 53) of blocked devices to other servers go the same way to dnsmasq on this router, and the reply carries the address of the server that was asked. Otherwise a phone behind an old router with a name server of its own never gets as far as its connection check. The answer itself is not changed. Encrypted DNS stays blocked. The table remembers at most 1024 such connections for one minute each, and further ones are dropped like before. These packets are not counted as usage. Turning the portal on or off restarts the enforcement service, which opens access for a moment.

**Reminder.** With the notice page on and a customer in the grace period, the table also holds sets of the devices that were seen lately, that just joined and that are being reminded, each with a time limit in the kernel. Devices behind the router of a customer are known by their TTL and led to the page without joining here. Only new connections to TCP port 80 of a device that just joined lead to the portal, for at most 60 seconds, or 75 after its page was opened. The portal ends this through the DSCP field of its answers, which the same table reads and clears. A reset from a portal that is not running ends it too. See the comment in enforce/gate.c. A change of any customer's access replaces the table and with it these sets, so a reminder that is open at that moment ends early.

**Speed limits.** A customer with a saved download or upload limit gets one nftables token bucket per direction, shared by all of the customer's devices. Zero means unlimited. The bucket holds one second at full rate plus 128 KiB, and packets above it are dropped, so TCP settles near the limit. It needs no extra package or kernel module. It is not a queue. Sharing a full line is separate, see below. Traffic with the router itself is not limited. Any change to the rules refills all buckets once. Dropped packets are not counted as usage.

**Fair sharing.** With `main.line` set to two speeds in Mbit/s, for example `'90 45'` for download and upload, the same process builds one HTB class per customer on the customer interface (download) and on the interface of the IPv4 default route (upload). Half of the speed is promised to all allowed customers in equal parts. The rest goes to High, then Normal, then Low, in equal parts within each. `fq_codel` in each class keeps one connection from delaying the others.
- The System page saves `main.line` through the root helper of `main.control`. It refuses while `tc` is missing. Saving restarts enforcement, which opens access for a moment.
- Install `kmod-sched-core` and `tc-tiny` or `tc-full` first. Without them the state says so and nothing is queued. A value that is not two whole numbers counts as off.
- `table netdev kahaf_share` gives the packets their class and drops nothing. On upload it sets the packet mark `0x4b41xxxx` on the customer interface, so do not combine it with policy routing by mark, such as mwan3 or pbr.
- The root queue has the handle `4b41:`. A root queue with another handle that the kernel did not choose itself, for example from SQM, is left alone, and sharing stays off.
- Traffic without a class passes without a limit: the router itself, personal and management networks. Set less than the measured speed, or these and the customers together can still fill the line.
- A failure removes these queues and never touches the access rules. State and queues are compared every 10 seconds, the default route every 2.
- Remove by hand: `nft delete table netdev kahaf_share` and `tc qdisc del dev INTERFACE root`.

**Failures.**
- A crash leaves the rules in place. procd restarts the service after 5 seconds without a limit on attempts, and the new process replaces the rules in one step.
- A clean stop, a closed gate or package removal deletes the tables and queues. Then every device is online. If the program and procd are both gone, use `nft delete table netdev kahaf_policy`.
- If billing.db cannot be read, the last rules stay. After a restore the new file is followed at once.
- After a reboot without a synchronized clock, plans are judged by the newest date in the records. A plan that ended after that date stays open until the clock is set. Blocks apply.
- If the clock is set but earlier than some records, the clock counts. An account with a later record is judged on the date of that record.
- A changed or missing table is repaired within about 12 seconds, a recreated interface or new router address within about 3.
- If any flowtable exists, blocked devices with offloaded connections may stay online. The rules stay, because they still stop new connections, but the panel says that enforcement is not reliable.

**Panel.** After sign-in the customer page shows the real state with counts of allowed and blocked devices. A service that has been silent for 15 seconds is reported as not responding.

**Limits.** A copied MAC address passes as the device it imitates. Customers behind their own router share its MAC. Traffic switched between customers without the router is not affected. A blocked or unregistered device on the customer interface cannot be reached from other networks through the router. DNS or web requests that the firewall redirects to the router are blocked, because they are not addressed to it. The limit is 2048 allowed devices. Above that the last rules stay.

Run `bash tests/policy_service.sh` for the unit and namespace tests. The installed-package check runs only in Actions. Neither covers physical hardware.

### Open after expiry

Since 0.59.0, off by default, switched on the page "Bangla QR" of the panel. A registered customer whose plan has ended, not one who is blocked by hand and not an unknown device, still reaches the servers of bKash, Nagad and WhatsApp messages, and up to 16 further names. The unprivileged half of access enforcement asks the name server of the router for them (127.0.0.1, port 53) and hands public IPv4 addresses, at most 128, to the half that writes the rules. Private addresses are never opened. An address is forgotten an hour after it was last seen. TCP port 80 still leads to the notice page. Each device gets 64 to 512 kbit/s in each direction, by dropping. Test: `tests/policy_service.sh`. How it is used: [PAYMENT-QR.md](../docs/PAYMENT-QR.md).

## Service control
`main.control=1` adds a root helper, `/usr/libexec/kahaf/control`. It needs `main.enabled` and `main.billing`. The System page in the billing panel uses it to change `main.traffic`, `main.portal` and `main.policy`. With `main.network=1` it also edits customer Wi-Fi, see below. Nothing else can be changed through it. In particular it cannot change `enabled`, `https`, `billing`, `control` itself, addresses or interfaces.

The helper listens on `/var/run/kahaf-control/control.sock` (root owner, service group, mode 0660) and checks the peer's user id with SO_PEERCRED. It runs fixed commands without a shell: `uci set`, `uci commit kahaf` and `reload` of the matching init script. The panel service itself stays unprivileged and passes on a request only for a signed-in session.

A request names the old and the new value. The helper refuses a stale old value, incomplete configuration, or uncommitted changes to `kahaf` made elsewhere, because a commit would save those too. "Saved, but the service did not start" is reported as a failure and the saved setting is shown. The page shows settings, not proof that a service works: the Overview reports that.

Rollback: set `main.control` to 0 and reload `kahaf-control`. Options that were already changed stay as they are.

### Customer Wi-Fi
`main.network=1` opens the Network page. It lists a `wifi-iface` only if it is an access point and its single `network` is an interface whose `device` is `main.customer`. Networks of the management or personal interface, shared networks and client links are neither listed nor changed. Radio options are a part of their own on the page, because other networks share the radio.

Before a change the helper copies `/etc/config/wireless` to `/etc/kahaf-control/wireless` (root, 0700 and 0600). It then sets the new values with `uci batch`, reads them back and runs `wifi reload`. The page asks for confirmation. The old file returns and Wi-Fi reloads when

- nobody confirms within 120 seconds, or the owner presses "Go back now"
- a step fails
- the helper stops, or starts after a crash or power cut and finds the copy, also with `main.control=0`

If the file was changed by somebody else in the meantime, the helper leaves it alone and drops its copy. The copy holds the old Wi-Fi password until then. The panel never receives a password. A new one travels over HTTPS and reaches `uci` through a pipe, not through the process list.

The page also sets `channel`, `htmode` and `txpower` of each radio (`wifi-device`), and `isolate` of the network itself. Offered are channels 1 to 11 and 36 to 48 and 149 to 161, up to 80 MHz. Channels with a radar wait are left out: there a radio can stay silent for longer than the two minutes. The only country it sets is BD, on all radios at once and only together with a 5 GHz channel from 149 on or automatic. With BD the lower 5 GHz channels are refused, without a country the upper ones, because hostapd would not start there. For any other country the helper cannot tell what is allowed. Other networks on the same radio change with it, also the owner's. `isolate` works within one network of one radio. It does not separate devices on different networks, radios or cables.

Names and passwords cannot hold an apostrophe or control characters. A reload can interrupt every network on the same radio for some seconds. `wifi reload` reports only that the request was accepted. Whether devices can connect is what the owner confirms.

### Personal Wi-Fi
The same page lists the access points on the interfaces whose `device` is `main.management`, apart from those of the customers. Name, password, security and state change the same way. An open network is refused, because the panel is reachable from there. "Add personal Wi-Fi" writes `kahaf_home2` or `kahaf_home5` in wireless, one per band and only while that name is free. Package removal leaves them in place.

### Guest Wi-Fi
With `main.network=1` the Network page also sets up one Wi-Fi for visitors on the first radio of each band.

- It writes only sections of its own: `kahaf_guest` and `kahaf_guest_dev` in network, `kahaf_guest`, `_wan`, `_dhcp` and `_dns` in firewall, `kahaf_guest` in dhcp, `kahaf_guest2` and `kahaf_guest5` in wireless. If one of these names is already used for something else, it refuses.
- The firewall zone rejects everything except address requests and DNS to the router, and forwards only to the zone named `wan`. Without that zone it refuses. The rules are loaded before the network exists.
- The subnet is the first free /24 in 10.77.0.0/16. Networks and routes that the router knows are skipped. It then stays the same. IPv4 only.
- A password is required (WPA2 / WPA3). Devices on one band are kept apart. Nobody has checked on a router whether that also holds between the two bands.
- Guests are not billed, limited or counted. A customer with the password uses the internet without a plan. Their traffic is outside the shared speed of `main.line`.
- The four files change as one. After a crash or a power cut either all old files return or all new ones stay. If somebody else changes one of them during the two minutes, all are left alone.
- Switching it off keeps the network and the password. Every save writes the zone and its rules again. Package removal leaves the guest Wi-Fi in place. To remove it, delete the sections above.

### Customer routers from outside
With `main.network=1` the Network page can open the web pages of devices on the customer network to the owner's ZeroTier network (control/reach.c). Off by default.

- It writes one rule, `kahaf_remote_customers`: from the zone `kremote` to the customers' zone, TCP 80, 443, 8080 and 8443, IPv4. It also sets `masq` of the customers' zone, so customer routers see this router as the visitor, and a router whose plan is over answers as well. Turning off deletes the rule and leaves `masq`, because the owner's own network uses it too.
- It needs `main.remote=1` with an address, the zone `kahaf_remote` with input and forward on REJECT, and one firewall zone that covers the customer interface alone. Otherwise it refuses and says what is missing. Turning off always works, unless another change waits.
- The change is checked, and a failed step brings the old file back. There is no question afterwards, because nothing here can lock the owner out.
- The owner enters one route at ZeroTier, which the page shows: the customer network one bit larger, through the ZeroTier address of this router. ZeroTier does not set that route on the router itself.
- Whoever knows the panel password can turn it on. What it opens are sign-in pages, so customer routers need passwords of their own.
- "Turn off" of line 5 in LuCI and a change to another ZeroTier network delete the rule.

### Customer DHCP
The same page changes `start`, `limit`, `leasetime` and `ignore` of a `dhcp` section whose `interface` has `main.customer` as its `device`. It uses the same copy, check, confirmation and return, with `/etc/config/dhcp` and `dnsmasq reload`. Only one change, Wi-Fi or DHCP, can wait for an answer at a time.

The subnet comes from the interface's `ipaddr` (with prefix or with `netmask`), prefix 16 to 29. A pool with another form is not listed. The range must fit the subnet without its first and last address. Lease times are 5 minutes to 7 days. Another form, such as `infinite`, can be kept. The router address cannot be changed here.

dnsmasq serves every network, so a reload interrupts address assignment and local DNS everywhere for a moment. Connected devices keep their address until renewal.

### Internet connection
`main.uplink` names one logical interface, for example `wan`. Empty is off. The Network page can then switch it between DHCP, PPPoE and a fixed IPv4 address, with optional DNS servers. An interface whose `device` is also `main.customer` or `main.management` is refused, so this page cannot cut off management.

It uses the same copy, check, confirmation and return, with `/etc/config/network` and `/etc/init.d/network reload`. netifd restarts only interfaces that changed. The copy can hold the PPPoE password until the answer, in a directory that only root can read. The panel never receives the password, only whether one is saved. A saved password stays in the file after a change to another type.

A fixed address must share a network with its gateway and must not overlap another interface with a fixed address. Overlap with an address that DHCP or PPPoE brings later cannot be checked. "Has an address" comes from `ubus` and does not prove that the internet works. Device, VLAN, MAC address, MTU and IPv6 are not changed. User name and password: up to 48 plain characters without an apostrophe.

Rollback: choose "Go back now", or do not answer. To close the page, empty `main.uplink`.

### Restart
`main.reboot` holds the plan in Dhaka time (UTC+6): `off`, `daily 04:30` or `5 04:30` with Sunday as 0. The System page writes it. The helper runs `/sbin/reboot` when

- a time service has set the clock (`policy/clock_rule.h`), and the planned time passed less than five minutes ago
- the router has been up for at least an hour, so a wrong clock cannot cause a restart loop
- no network change waits for its answer

A missed time is not made up. "Restart now" ignores the plan, the clock and the uptime, but also waits for a pending network change. procd stops the services in the normal order. With `main.control=0` nothing is planned.

### Kahaf and plain OpenWrt mode
`main.mode` is `kahaf` or `openwrt`. Any other value counts as `kahaf`, so a typing error never opens the network. With `openwrt` the init scripts of `kahaf-policy` and `kahaf-portal` behave as if their gates were closed: the rules are removed, every device on the customer network gets internet, and the notice page stops. The options `policy` and `portal`, all records, the billing panel and data usage collection stay as they are. The mode survives a restart.

The System page writes the option through the root helper and reloads both services. It needs `main.control=1`. Without the page: `uci set kahaf.main.mode=openwrt; uci commit kahaf; reload_config`.

This does not reset or replace any OpenWrt setting. Wi-Fi, DHCP and internet settings made in the panel stay.

### Usage history
`main.traffic_keep` is the number of full months of usage history to keep, 3 to 120. The default 0 keeps everything, and so does any value that cannot be read. The current month always stays in addition. The System page writes the option and reloads the collector.

The collector itself deletes, because it owns `usage.db`. It removes one whole month per transaction, never in the last minute before midnight, and logs each removal. Totals of a month disappear together with its device rows, so reports stay consistent and show those days as unrecorded. The file does not shrink, but its pages are used again. Billing backups never contain usage, so deleted usage cannot be restored.

"Delete by date" on the same page removes daily usage up to a date, for one customer or all, after a review that shows the days, customers and totals. The billing process does this in one transaction with a busy limit of three seconds. The collector goes on, and its counters are not touched. The last two days cannot be chosen, because a late reading can still add to them. One step takes at most 50,000 rows. A gap mark stays while another customer had the same device on that day.

## The Telegram bot
Since 0.61.0. `kahaf-bot.init` starts `/usr/libexec/kahaf/bot` as the user kahaf when the switches for the panel and billing are on. Without a token it waits and sends nothing. It has no listener and asks `api.telegram.org`, TCP 443, for messages. See [TELEGRAM.md](../docs/TELEGRAM.md).
