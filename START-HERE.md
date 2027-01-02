# Kahaf OS in one file

## For the owner

To give work to another AI, give it this file and copy this text with it:

> This is my Kahaf OS project: https://github.com/devtanvirul/kahaf-os. First read all of START-HERE.md, then the first part of HANDOFF.md. Look at the present state on GitHub and tell me in a few lines, in Bengali, what you understood and what should come next. Keep the rules written in the file. Do not ask me to do anything on the router without my permission.

- If the AI cannot open GitHub, download this file and put it in the chat. It explains the project by itself.
- The file to flash (.bin) is on the [Releases](https://github.com/devtanvirul/kahaf-os/releases) page and does not expire. **Only for the Cudy WR3000S V1, for no other router.**
- This repository is public. Put no password, key, backup or customer record here, and give none to an AI.

---

The rest is for whoever works on the project next, a person or an AI. It was written on 2026-12-26 for package 0.54.0. Where it disagrees with the code, the code is right. For what happened after that date read the first part of [HANDOFF.md](HANDOFF.md), [CHANGELOG.md](CHANGELOG.md) and the open pull requests.

## 1. What it is

Kahaf OS turns an OpenWrt router into a small internet provider's desk. The owner, Tanvirul Islam (called Arman in chats, [devtanvirul.com](https://devtanvirul.com/)), shares one internet line with paying customers in Bangladesh. Customers connect through the router's Wi-Fi, access points or routers of their own.

- The owner opens an **English admin panel** in the browser: customers, devices, monthly bills, payments, data usage, speed limits, Wi-Fi, backups.
- Customers see a **Bengali page** with their bill. It opens by itself when their plan is over, and as a reminder in the grace period.
- The router itself lets a customer's devices onto the internet or not, by the plan. Everything runs on the router. There is no cloud and no monthly service, except ZeroTier if the owner turns on access from outside.

It is one ordinary OpenWrt package, `kahaf-admin`. A second form is a complete image (.bin) that holds OpenWrt and the package together.

| | |
| --- | --- |
| Router | Cudy WR3000S V1 only. 256 MB memory, about 44 MB for programs and records, target `mediatek/filogic`, stock flash layout. |
| System | OpenWrt 25.12.6 |
| Package | `kahaf-admin` 0.71.1-r1, needs `libopenssl`, `libsqlite3` and `ca-bundle` |
| Languages | C11 for every program on the router, plain JavaScript, HTML and CSS without a framework for the pages. Python and Node.js only in tests. |
| Records | SQLite files on the router |

## 2. State on 2027-01-02

- docs/SETUP-BN.md, and the same as a PDF, is the owner's own guide from a reset to the last switch, asked for on 2027-01-01. Keep both in step with the buttons of the pages. Its pictures (docs/setup) come from the official OpenWrt 25.12.6 x86-64 root file system in a container with the sources of this package, setup/collect.png from tests/live_panel.sh serve with a made-up customer, never from the owner's router: the owner asked that nothing of theirs is used.
- 0.71.1 corrects colours and sizes of the customer page inside the panel, reported by the owner. The page that customers see was right. See PREVIEW-LOOKS in BUGS.md.
- 0.71.0 has a new look for the panel and the customer pages, with a moving picture and fonts that the router gives out itself. Everything else is as in 0.70.0. See [docs/PREMIUM.md](docs/PREMIUM.md). Public release [v0.71.0](https://github.com/devtanvirul/kahaf-os/releases/tag/v0.71.0) of 2027-01-02.
- 0.70.0 takes any amount for unpaid months: the oldest are cleared, the rest stays due, the last day is filled in. See [docs/PAY-NEXT-MONTH.md](docs/PAY-NEXT-MONTH.md). Public release [v0.70.0](https://github.com/devtanvirul/kahaf-os/releases/tag/v0.70.0) on 2027-01-01. Tested with made-up data only.
- 0.69.1 makes browsers fetch the LuCI pages again after a firmware update. Public release [v0.69.1](https://github.com/devtanvirul/kahaf-os/releases/tag/v0.69.1) on 2027-01-01, with the setup guide in Bengali as a PDF.
- 0.69.0 sends a sealed copy of everything on the router to the owner's Google Drive twice a day and brings a fresh router back from one file. See [docs/DRIVE.md](docs/DRIVE.md). Public release [v0.69.0](https://github.com/devtanvirul/kahaf-os/releases/tag/v0.69.0) on 2027-01-01. Tested against an imitated Google only.
- 0.68.0 puts the Overview in the order that the owner gave, shows states of the router only for a fault, and shows today's data of every customer in the list. See [docs/ORDER.md](docs/ORDER.md). Public release [v0.68.0](https://github.com/devtanvirul/kahaf-os/releases/tag/v0.68.0) on 2027-01-01. Tested with made-up data only.
- 0.67.0 puts every page of the panel in a new order without a new look, folds the bill on the customer page, shows the counted data of each device, and opens in seconds over a slow link such as ZeroTier on mobile data. See [docs/ORDER.md](docs/ORDER.md). Public release [v0.67.0](https://github.com/devtanvirul/kahaf-os/releases/tag/v0.67.0) on 2027-01-01. Tested with made-up data only.
- 0.66.0 brings the points of the owner's audit: monthly bills without an extra charge, billing summary, tabs, groups and notes of a customer, corrected receipts, daily backups, and the firmware update from the panel. See [docs/MONTHLY.md](docs/MONTHLY.md) and [docs/IMAGE.md](docs/IMAGE.md). Public release [v0.66.0](https://github.com/devtanvirul/kahaf-os/releases/tag/v0.66.0) on 2026-12-31. Tested with made-up data only.
- 0.65.0 lists the devices of the own network and of the guest Wi-Fi on the Devices page. Public release [v0.65.0](https://github.com/devtanvirul/kahaf-os/releases/tag/v0.65.0) on 2026-12-30. Tested with made-up data only.
- 0.64.0 lets the owner change every text and button of the customer pages and adds a WhatsApp button, see [docs/PORTAL-WORDS.md](docs/PORTAL-WORDS.md). Public release [v0.64.0](https://github.com/devtanvirul/kahaf-os/releases/tag/v0.64.0) on 2026-12-29. Tested with made-up data only.
- 0.63.0 brings the river design for the panel and the customer pages, see [docs/RIVER.md](docs/RIVER.md), and app 1.4.0 in the same colours. Public release [v0.63.0](https://github.com/devtanvirul/kahaf-os/releases/tag/v0.63.0) on 2026-12-29. 0.62.0 was merged but never published. Tested with made-up data only.
- 0.61.0 adds a Telegram bot for the owner, see [docs/TELEGRAM.md](docs/TELEGRAM.md). Tested against an imitated Telegram only.
- 0.60.0 lets the owner agree with a customer to pay next month, see [docs/PAY-NEXT-MONTH.md](docs/PAY-NEXT-MONTH.md). App 1.2.0 has a light mode. Tested with made-up data only.
- 0.59.0 lets customers pay by the owner's Bangla QR on the customer page, see [docs/PAYMENT-QR.md](docs/PAYMENT-QR.md). Tested with made-up data only.
- 0.58.0 adds an Android app for the owner, see [mobile/README.md](mobile/README.md), and the counts that its notifications need. Tested on an emulated phone only.
- 0.56.0 brings guest codes for free customers and the last day of grace as a date. main also holds 0.55.1 (#176), which finds the internet line by itself and shows the sockets. The image of run 52086283246 holds both, and by the owner's word 0.56.0 runs on the router. 0.56.1 puts the guest code into "Plan and access". 0.57.0 adds the days of grace to the bill. 0.57.1 repairs a connection that could hang while the customer page is shown. The owner asked for one image and one public release with all of it: look at the [releases](https://github.com/devtanvirul/kahaf-os/releases).
- 0.55.0 is the Ridge look with live speeds (#174). Its image has the SHA-256 `6cf56b094057508914d59f776dbfbb3d2820e955f024d0d8e3487cd8032770c4` and is kept as the release [v0.55.0](https://github.com/devtanvirul/kahaf-os/releases/tag/v0.55.0), see the first part of [HANDOFF.md](HANDOFF.md) and [docs/RIDGE.md](docs/RIDGE.md).
- The image of 0.54.0 is kept as the release [v0.54.0](https://github.com/devtanvirul/kahaf-os/releases/tag/v0.54.0). SHA-256 of the .bin: `92d4828323e2d2995e8947d18b5fc9e981dbc1d8dc902382ccf7391977b7261b`.
- **By machine, 0.54.0 and 0.55.0 are tested in emulators and simulated networks only.** The owner calls 0.54.0 stable. On 2026-12-27 the owner wrote the image of 0.55.0 to the router and reported that everything is fine, without details.
- On the real router, by the owner's reports: the image of 0.40.0 was written on 2026-12-24 and starts. Payments, blocking, unblocking, speed limits, counting, the notice page, and later the reminder on a real phone worked. On 2026-12-25 the panel's warning about other address servers was seen there, so it ran 0.50.0 or newer. The exact version was not read. Ask the owner to look at LuCI, System, Software.
- There is one router. It is in daily use and has real customers.

Not finished:

1. **TP-Link TL-MR3420 of one customer.** Phones behind it lose the internet for moments although the plan is valid. The cause is not proven. 0.54.0 repairs one fault that could look like this: two devices with one address after a restart. Test before installing 0.54.0: switch that router off, wait a minute, then LuCI, Network, Diagnostics, ping `10.66.0.88`. An answer means that another device has its address. Without an answer look at its cable, its port and its own Wi-Fi. See OLD-ROUTER-STALLS and ADDRESS-TWICE in [BUGS.md](BUGS.md).
2. **After 0.54.0 is installed**, switch every access point and customer router off and on once. Then check that phones behind the TP-Link Archer C64 (access point mode) stay connected for a day.
3. **Tests with real phones** that no emulator can do: the lists in [docs/REMINDER.md](docs/REMINDER.md), 5 GHz on a Motorola Edge 60 Pro after "Use a channel for Bangladesh", customer routers opened through ZeroTier, the certificate file of line 7.
4. **One day with everything on**: at least 60 MB of memory and 5 MB of disk free. No result was reported.
5. Open rows in [TASKS.md](TASKS.md) and [BUGS.md](BUGS.md).

## 3. Rules of the owner

These come from the owner and hold until the owner changes them. [AGENTS.md](AGENTS.md) has the short form.

- Everything written on GitHub is in English: release notes, install steps, documents, pull requests. Asked for by the owner on 2026-12-29. Only quoted texts of the customer page are Bengali.
- Write to the owner in Bengali, short, one step at a time with the exact names of the buttons. The owner uses a browser only: no terminal, no SSH.
- The admin panel stays English, the customer pages stay Bengali. The design is the one that the owner approved on 2027-01-02 (docs/PREMIUM.md): rendered pictures instead of flat ones, a colour for each thing, calm, no big warnings, no heavy English letters. It replaces the flat river of 2026-12-29. The older emulator v7.3 in `emulator/` stays frozen, never change that folder.
- **The router: ask before every single step** that touches it or its network: installing, flashing, restart, reset, bootloader, partitions, LAN4. A yes for one step is none for the next. Find and repair faults here first, no trial and error on the router. Never suggest deleting records.
- Never use or build a file with `ubootmod` in its name, and never tick "Force upgrade". Cudy's recovery cannot bring back a changed bootloader.
- Never ask for passwords, keys, tokens, serial numbers, raw backups or customer data, and never put them in this public repository.
- Work on a branch and through a pull request. No direct commit to main, no force-push. The owner has allowed merging once all checks pass on the last commit. Look at main's checks afterwards.
- Never weaken or skip a test to get a green result. Say plainly what was tested only in an emulator.
- Firmware is never published automatically. A release is made only when the owner asks for that one.
- Keep HANDOFF, STATUS, TASKS, BUGS, CHANGELOG and section 2 of this file current.

## 4. What it can do

Every feature is off after a fresh installation until the owner turns it on, except the protection against other address servers, which runs with the panel. [docs/REQUIREMENTS.md](docs/REQUIREMENTS.md) lists each one with its limits.

| Part | What it does |
| --- | --- |
| Overview | State of the router and lines, live speeds of the line and of customers, counts, devices online, usage by day to year, customers that need attention, warnings |
| Customers | Name, phone, monthly fee, several devices each, plan dates, grace period, free plan, block, speed limits, priority, search in all accounts, portal preview |
| Devices | Who is connected with which address, on the customer network, the own network and the guest Wi-Fi, names of customers, "Approve" for a new device, "Check connection", link to the page of a customer's router |
| Billing | Payments in taka or months, credit, correction, reversal, receipts, collections of a month, "Collect bill", texts of the customer pages |
| Backups | Three rotating copies on the router, encrypted download, import, restore after a review of what changes |
| Copies in Google Drive | The whole router, sealed, twice a day, and back after a reset (LuCI page) |
| Usage | Upload and download per device and customer by day, week, month and year, in two-hour parts for the last eight days |
| Network | Customer, guest and personal Wi-Fi, channels, address range, connection to the provider (DHCP, PPPoE, fixed, VLAN), customer routers from outside. A change goes back by itself unless the owner confirms it within two minutes. |
| System | Services on or off, monitoring settings, planned restart, fair sharing of the line, plain OpenWrt mode |
| Quick find, Router test, Portal preview, Firmware update | Search with Ctrl+K, one check of all services and of one device, the Bengali page of any customer, the steps of an upgrade with a check of the file |
| Database | Storage in use, clearing of backups, receipts, usage and customers |
| Customer pages | Notice for an expired plan, reminder in the grace period, page for a device that is not registered with its MAC address |
| LuCI, Services, Kahaf OS | First setup, customer network, certificate, owner password, panel and LuCI through ZeroTier, own certificate authority |

How access is decided: active, free and grace pass. Blocked, expired and unregistered do not. A date changes at midnight in Dhaka. The grace period is 5 days unless set otherwise. Since 0.57.0 each day of it costs a thirtieth of the monthly fee.

## 5. How it works

```
Owner's browser ── HTTPS 8443 ── httpsd-billing ── local socket ── billing (writes billing.db)
                                                                     │
Customer's phone ─ br-kcustomer ─ nftables ─ internet                │
                       │             ▲                               │
                       │             └── policy, ports, traffic ── read billing.db
                       └─ HTTP 8080 ─ portal (Bengali pages)
```

The networks on the owner's router: the own network `192.168.1.0/24` with LuCI and the panel at `https://192.168.1.1:8443/`, and the customer network `br-kcustomer` with the router at `10.66.0.1`. Devices get addresses from 10.66.0.20 on. Use 10.66.0.2 to 10.66.0.19 for addresses typed in by hand. LAN4 is the owner's personal way in and stays untouched.

| Program in `/usr/libexec/kahaf/` | Service | Task | Source |
| --- | --- | --- | --- |
| `httpsd-billing`, `httpsd` | `kahaf-https` | Panel over HTTPS, bound to the owner's network | `native/panel/`, pages in `host/` |
| `billing`, or `admin` without billing | `kahaf` | Writes the records, sign-in, backups | `policy/`, `backend/`, `native/` |
| `policy` | `kahaf-policy` | Internet by plan, speed limits, fair sharing, way to the notice page | `enforce/` |
| `portal` | `kahaf-portal` | Bengali pages | `portal/`, `policy/portal_page.c` |
| `traffic` | `kahaf-traffic` | Counts bytes per device | `traffic/` |
| `ports` | `kahaf-ports`, `kahaf-addresses` | Stops address servers of other routers, keeps addresses over a restart | `ports/` |
| `control` | `kahaf-control` | Root helper that can change a few named settings and nothing else | `control/` |
| `/usr/libexec/rpcd/kahaf-drive` | `kahaf-drive` | Sealed copies for Google Drive and the restore | `drive/` |
| `/usr/libexec/rpcd/kahaf` | `kahaf-renewal`, `kahaf-tunnel`, `kahaf-luci` | Setup page in LuCI, certificates, ZeroTier | `setup/`, `openwrt/kahaf-admin/files/luci/` |

Files on the router: switches in `/etc/config/kahaf` (each explained in [kahaf.config](openwrt/kahaf-admin/files/kahaf.config)), private data in `/etc/kahaf`. There `state/billing.db` holds customers, devices, the ledger, receipts and texts, `state/usage.db` the daily usage, `state/hours.db` the parts of the day, and `state/admin.verifier` the check value of the owner's password. An upgrade with "Keep settings" keeps them all. **A reset deletes them all**, only a backup kept elsewhere brings them back, best the one in Google Drive (docs/DRIVE.md). `/etc/kahaf-drive` holds its address and key.

Ideas that the code relies on:

- **The ledger only grows.** A payment, correction or reversal is a new row. Money is in whole taka, days are Dhaka days.
- **Review, then confirm.** Every change shows its result first and is saved with a value that works once and for 60 seconds.
- **The clock.** Records are refused until the router got its time from the internet, because plans depend on dates.
- **A device is its MAC address.** That holds on this network only. Devices behind a customer's own router all appear as that router. Phones may use a private MAC address.
- **Least privilege.** The programs drop root. Only the helpers of `control` and `setup` keep it, and they accept a few fixed requests. The customer page and the panel listen on their own network only.
- **HTTPS cannot be redirected.** The notice page opens through the connection check of the phone (plain HTTP). So a phone that is connected while its plan ends may need its Wi-Fi off and on.
- **Flow offloading must be "None"** in LuCI, Network, Firewall. Otherwise packets pass the counters and rules.

Details: [openwrt/SERVICE.md](openwrt/SERVICE.md) for every service, [openwrt/HTTPS.md](openwrt/HTTPS.md) for sign-in and certificates, [docs/REMINDER.md](docs/REMINDER.md), [docs/REMOTE-ACCESS.md](docs/REMOTE-ACCESS.md), [backend/STORAGE.md](backend/STORAGE.md), [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).

## 6. The repository

| Folder | Content |
| --- | --- |
| `backend/` | Billing rules, ledger, customers, sign-in |
| `policy/` | Panel operations, backups, reports, customer pages |
| `enforce/`, `ports/`, `traffic/`, `portal/`, `control/`, `setup/`, `native/` | The programs of section 5 |
| `host/` | JavaScript and CSS of the panel. The Python server there is for tests only. |
| `openwrt/` | Package recipe, start scripts, LuCI pages, image build, tests in emulated OpenWrt |
| `emulator/` | The approved design v7.3, a demo with invented data. Frozen. |
| `tests/` | Everything that a computer can check |
| `docs/`, `firmware/` | Requirements, hardware tests, image, safety gates |

| Document | Read it for |
| --- | --- |
| [HANDOFF.md](HANDOFF.md) | Newest state, next steps, lessons. The first part counts, "History" is old. |
| [CHANGELOG.md](CHANGELOG.md) | What each version changed, newest first |
| [BUGS.md](BUGS.md) | Every fault with cause, how to reproduce it, test and way back |
| [TASKS.md](TASKS.md) | What is done and open |
| [STATUS.md](STATUS.md) | What was tested for each version, and what was not |
| [docs/PHASE11.md](docs/PHASE11.md) | Results on the owner's real router |
| [docs/IMAGE.md](docs/IMAGE.md) | The .bin: what is in it, how to write it, the way back |
| [docs/BENCH.md](docs/BENCH.md) | Order of the tests on the real router |

## 7. How it came to be

| When | What |
| --- | --- |
| Before 2026-12-20 | The emulator v7.3, a demo in the browser. The owner approved its look and functions. |
| 2026-12-20 to 22, phases 1 to 11 | Billing rules in C, SQLite ledger, customers, sign-in, HTTPS panel, package for OpenWrt, and access, counting and mode changes proven in virtual networks |
| 2026-12-23, 0.7 to 0.38 | The packaged panel with payments, customer page, enforcement, speed limits, Wi-Fi, LuCI setup, look of v7.3. First installation on the real router, first tests there, panel through ZeroTier. |
| 2026-12-24, 0.39 to 0.46 | Database page, the first images. The owner wrote 0.40.0 to the router, reset it and set it up anew. Page for new devices, MAC address on the page, LuCI from outside, certificates that renew themselves, payment reminder, own certificate authority. |
| 2026-12-24 and 25, 0.47 to 0.49 | Old customer routers, 5 GHz in Bangladesh, personal Wi-Fi, customer routers from outside, reminder on every phone |
| 2026-12-25, 0.50 to 0.53 | Address servers of other routers blocked, names of customers in Devices, new look of the customer pages, instant answers for access points, "Stay signed in on this device" |
| 2026-12-26, 0.54 | Addresses survive a restart of the router |

## 8. Changing, testing and delivering

Tests that run on any Linux computer: `bash tests/check.sh` first, then the script for the part that changed, for example `tests/billing.sh`, `tests/storage.sh`, `tests/admin.sh`, `tests/native.sh`, or as root `tests/billing_panel.sh`, `tests/portal_service.sh`, `tests/policy_service.sh`, `tests/traffic_service.sh`, `tests/ports_service.sh`, `tests/setup_page.sh`. [docs/TESTING.md](docs/TESTING.md) describes them. "SKIP" is not a pass.

| Workflow on GitHub, tab Actions | Starts | Does |
| --- | --- | --- |
| Kahaf checks | Every pull request and main | All tests of the programs |
| OpenWrt SDK check | Pull requests that touch the package | Builds it and installs it in an emulated OpenWrt |
| Image for the Cudy WR3000S V1 | By hand on main | Builds the .bin, compares it with OpenWrt's official file, starts it twice in an emulator. The download lasts three days. |
| Keep an image as a release | By hand on main | Takes the .bin of such a run, checks its SHA-256 and keeps it as a release for good |
| Signed package for the hardware test | By hand, by the owner | The package alone (.apk) with a key of its own |

A new version: raise the number in `openwrt/kahaf-admin/Makefile`, `openwrt/INSTALL.md`, `openwrt/lab/install.sh` and `openwrt/lab/install-init`, write the changelog, open a pull request, wait for all checks, merge, look at main. Then, if the owner wants a file, start the image workflow, and the release workflow with its run number and SHA-256.

To build without these workflows: `openwrt/sdk.sh` downloads OpenWrt's SDK with a pinned checksum and builds the package, and with `IMAGE_DIR` set also the image. The steps are in [image.yml](.github/workflows/image.yml).

## 9. The image

Only for a Cudy WR3000S V1 that already runs OpenWrt 25.12 and shows "Cudy WR3000S v1" in LuCI without "(OpenWrt U-Boot layout)". Another model has other hardware and another flash map, so the same file can leave it unable to start. LuCI refuses it there, and "Force upgrade" would remove that protection. Another router model needs its own build with its own tests, which does not exist.

Before writing: LuCI's "Generate archive", the panel's "Backups, Download", a computer on a cable, Cudy's recovery at hand. "Keep settings" stays ticked, no reset afterwards. All steps and the way back are in [docs/IMAGE.md](docs/IMAGE.md).
