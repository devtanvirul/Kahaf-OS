# Phase 12 · Package 0.71.1, the customer page inside the panel in its right colours
Reported by the owner on 2027-01-02 with pictures of the panel. Cause, fix, test and rollback: PREVIEW-LOOKS in BUGS.md. Only the previews in the panel change.

# Phase 12 · Package 0.71.0, a new look for the panel and the customer page
Asked for by the owner on 2027-01-02 with a release: the panel and the customer page like the emulator of the same evening, with the moving picture of the customer page on the Overview too, and nothing else added. Public release [v0.71.0](https://github.com/devtanvirul/kahaf-os/releases/tag/v0.71.0) on 2027-01-02 with the .bin, app 1.4.0 and the guide in Bengali.

- What is where, limits and rollback: docs/PREMIUM.md.
- App 1.4.0 is unchanged, chosen by the owner. No table, file or rule changed.
- Not tested: the real router, a real phone and its sign-in window.

# Phase 12 · Package 0.70.0, any amount for unpaid months
Asked for by the owner on 2027-01-01 with a release: months that a customer does not pay pile up, and whatever the customer gives clears the oldest ones, without credit, discount or extra steps. Public release [v0.70.0](https://github.com/devtanvirul/kahaf-os/releases/tag/v0.70.0) on 2027-01-01 with the .bin, app 1.4.0 and the guide in Bengali.

- Rules, files and rollback: docs/PAY-NEXT-MONTH.md. Cause and repair of the two faults: ARREARS in BUGS.md.
- App 1.4.0 is unchanged. No table or file changed.
- Not tested: the real router, a real phone.

# Phase 12 · Package 0.69.1, a new LuCI page after a firmware update
Reported by the owner on 2027-01-01 after the update of the real router to 0.69.0. Cause, fix and rollback: LUCI-OLD-PAGE in BUGS.md. Public release [v0.69.1](https://github.com/devtanvirul/kahaf-os/releases/tag/v0.69.1) on 2027-01-01 (Dhaka) with the .bin, app 1.4.0 and the setup guide in Bengali as a PDF.

# Phase 12 · Package 0.69.0, copies of the whole router in Google Drive
Asked for by the owner on 2027-01-01: everything on the router twice a day to the owner's own Google Drive, by itself, secure, and back after a reset from one file, with a release to install.

- Set-up, security, tests, limits and rollback: docs/DRIVE.md.
- App 1.4.0 is unchanged.
- Public release [v0.69.0](https://github.com/devtanvirul/kahaf-os/releases/tag/v0.69.0) on 2027-01-01 (Dhaka) with the .bin and app 1.4.0.
- Rollback: **Turn off** in the LuCI line, install 0.68.0. Nothing is stored differently.
- Not tested: the real Google, the real router, a real phone.

# Phase 12 · Package 0.68.0, the owner's order of the Overview
Asked for by the owner on 2027-01-01 with a GitHub release: seven parts of the Overview in a given order, without the six boxes for the state of the router, and today's data in every line of the customer list.

- What changed, tests and rollback: docs/ORDER.md.
- App 1.4.0 is unchanged.
- Public release [v0.68.0](https://github.com/devtanvirul/kahaf-os/releases/tag/v0.68.0) on 2027-01-01 (Dhaka) with the .bin and app 1.4.0.
- Rollback: install 0.67.0. Nothing is stored differently.
- Not tested: the real router, a real phone.

# Phase 12 · Package 0.67.0, the order of the pages and a fast start
Asked for by the owner on 2026-12-31 with a brief of 17 points: every page of the panel and the customer page easier to manage in the present look, no lost record, faster, then a GitHub release once all checks pass. The same day the owner reported that the panel opens very slowly over ZeroTier on mobile data and that the count boxes of the Overview are too big.

- What changed, cause of the slow start, measurements, tests and rollback: docs/ORDER.md.
- App 1.4.0 is unchanged.
- Public release [v0.67.0](https://github.com/devtanvirul/kahaf-os/releases/tag/v0.67.0) on 2027-01-01 (Dhaka) with the .bin and app 1.4.0.
- Rollback: install 0.66.0. Nothing is stored differently.
- Not tested: the real router, a real phone, the real ZeroTier link.

# Phase 12 · Package 0.66.0, the owner's audit and firmware from the panel
Asked for by the owner on 2026-12-31: every point of an audit of the panel, the firmware update from the panel because LuCI is out of reach for the owner, a faster panel, no lost record, then the merge and a public release with the app once everything passes. It takes the place of #199.

- What changed: CHANGELOG. Billing, notes and corrections: docs/MONTHLY.md. Firmware: docs/IMAGE.md.
- App 1.4.0 is unchanged.
- Public release [v0.66.0](https://github.com/devtanvirul/kahaf-os/releases/tag/v0.66.0) on 2026-12-31 with the .bin and app 1.4.0.
- The step from 0.65.0 to 0.66.0 still needs LuCI once, because 0.65.0 has no Firmware update page. The page needs the System page switched on.
- Tested here: tests/upgrade.sh takes 62 made-up customers from 0.54.0 to this version and back without a changed record, tests/live_panel.sh uses every new part in a browser.
- Rollback: install 0.65.0. It ignores notes, groups, corrections and device names and keeps them. Set the extra charge back to On first, 0.65.0 knows no monthly bills.
- Not tested: the real router, a real phone, writing a real flash.

# Phase 12 · Package 0.65.0, devices at home and of guests

Asked for by the owner on 2026-12-29: the Devices page showed the customer network only. The devices on the owner's own Wi-Fi and on the guest Wi-Fi are listed too, and it goes to GitHub if everything passes. The owner asked for the public release after the merge.

- Request 97 (policy/nearby.c) reads the same kernel table, bridge and leases as request 47, for the management interface or for br-kguest. host/nearby.js shows them. The Telegram bot may not ask for them.
- Tested here: tests/billing_panel.sh with made-up devices on three separate networks, wrong requests, a slow and a broken answer, 320 to 1280 px.
- Limits: a guest Wi-Fi that was made by hand in LuCI with another bridge is not listed. Devices behind another router do not appear, and those on an access point count as cable. A phone that left stays "seen recently" for up to five minutes.
- Rollback: install 0.64.0, or revert the commit. Nothing is stored.
- Public release [v0.65.0](https://github.com/devtanvirul/kahaf-os/releases/tag/v0.65.0) on 2026-12-30 (Dhaka) with the .bin and app 1.4.0.
- Not tested: the real router, a real phone.

# Phase 12 · Package 0.64.0, the owner's words on the customer pages
Asked for by the owner on 2026-12-29: every text and button of the customer pages changeable in the panel, a WhatsApp button with the owner's own link, something else than a boat for the days left (the ring was chosen from samples), no boat in the dashboard, its counts as a grid of boxes. Merge, image and public release were asked for the same day, once everything passes.

- How it works, limits, tests and rollback: docs/PORTAL-WORDS.md.
- App 1.4.0 is unchanged.
- Public release [v0.64.0](https://github.com/devtanvirul/kahaf-os/releases/tag/v0.64.0) on 2026-12-29 with the .bin and the app.
- Not tested: the real router, a real phone, the real WhatsApp.

# Phase 12 · Package 0.63.0, the river
Asked for by the owner on 2026-12-29: a better looking panel and portal with the backend unchanged. A sample was approved the same day, to be built in full and released in place of 0.62.0, with even margins and with Pay and Open in every line of a customer.

- What changed, features kept, sizes, tests and rollback: docs/RIVER.md.
- App 1.4.0 in the same colours, signed with the owner's key, in release/.
- Public release [v0.63.0](https://github.com/devtanvirul/kahaf-os/releases/tag/v0.63.0) on 2026-12-29 with the .bin and the app.
- Not tested: the real router, a real phone.

# Phase 12 · Package 0.62.0, the waterfront look
Asked for by the owner on 2026-12-29 with a patch and two samples: a new look for every page, with a picture that follows the time in Dhaka, for phones from 320 px on, without a larger image and without losing a feature. Merge, image and release were asked for the same day, once everything passes.

- What changed, sizes, tests and rollback: docs/WATERFRONT.md.
- App 1.3.0 with the same colours, asked for by the owner the same day for the same release. Signed with the owner's key, in release/.
- Not tested: the real router, a real phone.

# Phase 12 · Package 0.61.0, a Telegram bot
Asked for by the owner on 2026-12-29 and approved after two layouts: every control over a customer that the panel has, in Telegram, and adding customers. The owner wants it in one image and one public release together with 0.60.0 and app 1.2.0, and the image smaller if nothing is lost.

- How it works, its rules, limits and rollback: docs/TELEGRAM.md.
- Tested here: tests/bot.sh, tests/live_panel.sh, tests/setup_page.sh, tests/init.sh, with made-up customers and an imitated Telegram.
- Not tested: the real Telegram, the real router, a real phone.

# Phase 12 · Package 0.60.0, pay next month
Asked for by the owner on 2026-12-28 and approved on 2026-12-29 after three layouts: customers who pay two months together, with a last day of internet that the owner sets after a call, the unpaid months and the total on the customer page, two better texts there, and a light mode in the app.

- Rules, limits and rollback: docs/PAY-NEXT-MONTH.md. App: mobile/README.md.
- Tested here: tests/billing.sh, tests/admin.sh, tests/portal_service.sh, tests/live_panel.sh, tests/mobile.sh, with made-up customers.
- Not tested: the real router, a real phone.

# Phase 12 · Package 0.59.0, pay by Bangla QR
Asked for by the owner on 2026-12-28 and approved after six layouts: the owner's Bangla QR on the customer page, a request with name, amount and last four digits that only the owner can confirm, and bKash, Nagad and WhatsApp text after expiry. The owner asked for the .bin, the app if it needs a change, and a public release with notes.

- How it works, its rules, limits and rollback: docs/PAYMENT-QR.md.
- Tested here: tests/scan.cjs, tests/portal_service.sh, tests/policy_service.sh, tests/live_panel.sh, tests/mobile.sh, with made-up customers and a made-up QR.
- Not tested: the real router, a real phone, the real QR of the owner, and whether the bKash, Nagad and WhatsApp apps load with the listed names.

# Phase 12 · Package 0.58.0, an app for the owner's phone
Asked for by the owner on 2026-12-28: an Android app that controls everything, opens customer routers and access points as the browser does, made in Rust, small, checked for security, with notifications from the start.

- The app is in mobile/, its decisions in mobile/core (Rust), see mobile/README.md. The router part is policy/watch.c, native/panel/watch.h and host/pocket.js, see openwrt/HTTPS.md.
- Tested here: the Rust half against the packaged panel, against imitations with other certificates and against forged certificates of the owner's authority (tests/live_panel.sh app), sources and APK (tests/mobile.sh), and the app by hand on an emulated Android 14 with made-up customers, see docs/TESTING.md.
- The owner reported on 2026-12-28 that app 1.0.0 runs on the own phone, also through ZeroTier on mobile data, and opens a customer router. No details and no measurements.
- Merged with #182 (05e4e1d). The owner asked for one public release with the .bin and the APK (release/, .github/workflows/release.yml).
- Not tested: 0.58.0 on the real router, so no notification from it yet; a router page over HTTPS in the app; other phones.

# Phase 12 · Package 0.57.1, a connection that waited for nothing
Found on 2026-12-27 by the tests of 0.57.0 and older than it, see PORTAL-FEED in BUGS. The owner asked to repair it before the public release, which then holds 0.56.1, 0.57.0 and 0.57.1.

- Tested here with real nftables rules in network namespaces: the new step in tests/portal/service.py hangs with the rules of 0.57.0 and passes with these.
- Not tested: a real phone and the real router.

# Phase 12 · Package 0.57.0, the bill grows with the days of grace
Asked for by the owner on 2026-12-27 with a picture of the customer page: the bill of a customer in the grace period grows each day by a thirtieth of the monthly fee. The owner confirmed the example of 500 + 950 = 1,450 taka for 57 days, and chose that this amount pays those days and a new month from today. The owner wants it in one image and one public release with 0.56.1.

- The rules are in backend/billing.c (billing_overdue, billing_charge, billing_total, billing_daily), see backend/README.md. The records keep their form, see backend/STORAGE.md.
- Tested here: the sums for many fees and days, corrections, reversals and customers switched off by hand (tests/billing.sh, tests/admin.sh), the customer page (tests/portal_service.sh), and the Overview, the page, the payment and the history in Chrome (tests/live_panel.sh).
- Not tested: a real phone and the real router.

# Phase 12 · Package 0.56.1, a guest code in the plan
The owner reported on 2026-12-27 that the guest code does not appear for a customer that exists when the fee is set to 0. Seen here with 0.56.0: "Plan and access" shows nothing about a code while 0 is typed. After "Confirm" the card has "Create". Now the field is in that dialog. The owner asked for the image and for a public release of it.

- Tested here: tests/live_panel.sh, from 1,000 taka to free with a typed code, only the code, a used code, and removal.

# Phase 12 · Package 0.56.0, guest codes and a date for grace
Asked for by the owner on 2026-12-27: a code for free customers with which a new device joins by itself, seen first as a picture and then approved, with codes typed by hand too. And the grace period as a date beside the days. The owner wants it in one image with 0.55.1.

- The code is one row in portal_ack, see backend/STORAGE.md. policy/guest_code.c saves and joins, portal/attempts.c limits guessing, host/voucher.js is the part in the panel.
- Tested here: joining from separate network devices and in Chrome, limits, blocked and paying customers, spoofed origins and addresses, backup and restore (tests/portal_service.sh), the panel (tests/live_panel.sh, tests/billing_panel.sh), and from 0.54.0 to this version and back (tests/upgrade.sh).
- Not tested: a real phone and the real router.

# Phase 12 · Package 0.55.1, the internet line and the sockets
Asked for by the owner on 2026-12-27 with two pictures from the real router on 0.55.0: customer speeds show, but the graph of the line is empty and the internet line, which is PPPoE, is "Not configured". And a new wish: which socket runs at 100 and which at 1000 Mbps.

- Cause: the device name of the line comes only from kahaf.main.wan, an optional choice in LuCI that nothing had needed much before 0.55.0. Now status_wan in native/status.c takes the default route when it is empty.
- Tested here: made route tables and sockets (tests/status.c), and the whole panel without a chosen device, line found by its route (tests/live_panel.sh).
- Not tested: a real PPPoE line, and the names and speeds of the real sockets. No emulator here has the switch chip.

# Phase 12 · Package 0.55.0, the Ridge look and live speeds
Ordered by the owner on 2026-12-26 with the file Kahaf-OS-Ridge.html and a picture of the customer page as references. The owner asked for no gradients, for no Bengali inside the panel, and for work without a stop until the image exists. [docs/RIDGE.md](docs/RIDGE.md) has every feature, what was measured and what was left out of the demo.

- Tested here with 62 made-up customers, 72 devices and real forwarded packets in network namespaces (tests/live_panel.sh): every speed is what was sent, at most 0.4 percent off over 24 seconds.
- Tested here from the released source of 0.54.0 to this version and back (tests/upgrade.sh): every row of both stores, the password, the certificate and all files are the same after the upgrade, a restart, a second upgrade, the restore of an old backup, the way back and a full disk.
- On 2026-12-27 the owner wrote the image of 0.55.0 to the router and reported that everything is fine, without details.
- Not tested by machine: the real router, its flash, its radios and its processor under load, and real phones.

# Project guide and a lasting release, no new package
Asked for by the owner on 2026-12-26. [START-HERE.md](START-HERE.md) explains the whole project in one file. .github/workflows/release.yml keeps the image of a finished run as a release. Its script was tried here with a stand-in for GitHub: it publishes a matching file, and refuses a wrong checksum, a run of another branch, an extra file and a malformed number. The programs do not change, so 0.54.0 stays the newest package.

# Phase 12 · Package 0.54.0, addresses survive a restart
Asked for by the owner on 2026-12-26: phones behind one customer router, a TP-Link TL-MR3420 with a valid plan, get "no internet" again and again, while its WAN address 10.66.0.88 stays and other routers run well. The owner asked for a review of this code. Read: the rules for approved customers, speed limits, the customer page, DNS, addresses, rules at the ports and periodic work.

- Proven here: after a restart of the router, dnsmasq gives new devices addresses that quiet devices still use (9 of 80 in tests/addresses.py). 0.53.0 made this easier, because it no longer looks if an address is in use. 0.54.0 keeps the list.
- Not proven: that this is what happens to the TL-MR3420. The owner can see it by pinging 10.66.0.88 while that router is off.
- Not the cause in a simulation: approved customers are never led to the customer page. In two runs of 170 seconds with 17 changes of other customers each, none of about 8400 packets was lost. With the speed limit full, by downloads, uploads or a stream that ignores losses, no connection check of about 540 failed, and up to 2.3 percent of small packets were lost. Without a limit, 8 downloads through a slow router lost 11.9 percent and one check of 190 failed, so its own Wi-Fi can do it too.
- The kernel here has no fq_codel and no switch chip. The cable, the port and the Wi-Fi of the TL-MR3420 cannot be tested here. Not on the router yet. See ADDRESS-TWICE and OLD-ROUTER-STALLS in BUGS.

# Phase 12 · Package 0.53.0, quiet access points and signing in without the password
Asked for by the owner on 2026-12-25: phones behind access points (a TP-Link Archer C64 in access point mode, its WAN socket on LAN 1) lose the internet, to be solved without touching the access points, and the panel asks for the password again and again. Measured with dnsmasq 2.93 of OpenWrt 25.12.6: a new device waits 3.0 seconds for its offer, an access point that asks meanwhile waits as long, or 6.0 seconds with eight new phones, and with `noping` at most 0.05 seconds. That an Archer C64 turns its server on because of this is likely by TP-Link's own description, but not proven. The stand-in for it assumes one second. The sign-in was tested with the real worker and listener in Chrome. No real access point or phone took part. Not on the router yet. See AP-SMART-DHCP and PASSWORD-AGAIN in BUGS.

# Phase 12 · Package 0.52.0, new look of the customer pages
Asked for by the owner on 2026-12-25: more professional, smaller text, better aligned, and a working devtanvirul.com link everywhere. Tested with the real portal and kernel neighbours, in Chrome at 393, 360 and 320 pixels, with long names and large amounts. No real phone took part. Not on the router yet.

# Phase 12 · Package 0.51.0, customer names on the Devices page
Asked for by the owner on 2026-12-25 with a screenshot: two registered customer routers were called "Unnamed device". Tested with the real worker, several hundred customers, the longest names, and the panel in Chrome at 360 pixels, also with broken answers. Not on the router yet.

# Phase 12 · Package 0.50.0, other address servers on the customer network
Asked for by the owner on 2026-12-25 with three screenshots: the same phone has 10.66.0.86 on one connection and 192.168.0.98 with gateway 192.168.0.50 on another. At that address the owner found the sign-in page of a D-Link R15. See [SERVICE](openwrt/SERVICE.md#other-address-servers) and FOREIGN-DHCP in BUGS. Tested with real nftables rules, bridges and packets in network namespaces, and the panel in Chrome. That OpenWrt refuses to serve beside another server was shown with its real 25.12.6 start script and udhcpc; whether that happened on the owner's router is not known. The separation of the cabled sockets inside the switch chip needs the real router: no test here has that chip. Not on the router yet.

# Phase 12 · Package 0.49.0, reminder on every phone in the grace period
Asked for by the owner on 2026-12-25, see [REMINDER](docs/REMINDER.md#a-new-connection). Tested with real nftables rules and the real page, in network namespaces: a phone behind a translating router with the checks of Android, iPhone and Windows and with Chrome, several phones one after the other, and two phones behind two access points in a row. A refused and a hanging page cost a moment and not the internet. Phones are stand-ins by their documentation. No real phone and no real customer router took part. Not on the router yet.

# Phase 12 · Package 0.48.0, customer routers from outside
Asked for by the owner on 2026-12-25, with the switch in the panel. Tested with the rules that the real fw4 of OpenWrt 25.12.6 prints, in network namespaces with the real gate: a phone behind the ZeroTier interface opens the page of a customer router, also when the plan is over, and reaches neither its other ports nor the owner's network nor the internet, and the customer router does not reach the phone. A real ZeroTier network, phone and customer router took no part. Not on the router yet.

# Phase 12 · Package 0.47.1, customer routers open from the owner's network
Asked for by the owner on 2026-12-25. The owner made the same two settings by hand in LuCI, and the customer router's page opened. Tested here with the rules that the real fw4 of OpenWrt 25.12.6 prints, in network namespaces with the real gate: the owner reaches the customer router with a valid and with an expired plan, the customer router does not reach the owner's network or LuCI, and the notice page works as before. "Create customer network" itself is tested in LuCI on the emulated router only.

# Phase 12 · Package 0.47.0, old routers, 5 GHz in Bangladesh, personal Wi-Fi
Asked for by the owner on 2026-12-24 after trying several phones and old routers. The redirect is tested with real nftables rules, a translating router in between and a phone behind it that asks 8.8.8.8. By the owner's report the page opens there when its address is typed, so only the way to it was missing. The owner's 5 GHz radio runs on channel 36 without a country (LuCI, 2026-12-25). That this hides it from the Motorola phone is likely, not proven: it shows after the change. No real radio, old router or phone took part in the tests. Not on the router yet.

# Phase 12 · Package 0.46.0, the owner's own certificate authority
Chosen by the owner on 2026-12-24, see [HTTPS](openwrt/HTTPS.md#the-owners-own-authority). Tested with OpenSSL as a strict client, and in the emulated router with Chrome: refused before the file is installed, open afterwards at both addresses, also after a renewal, and refused for an address outside of it. No real Android, iPhone or Windows took part. Not on the router yet.

# Phase 12 · Package 0.45.0, payment reminder in the grace period
Fourth of the four features ordered on 2026-12-24, see [REMINDER](docs/REMINDER.md). Tested with real nftables rules and forwarded packets, and with a stand-in for a phone that joins, asks the connection check, opens the page in Chrome and leaves it. No real phone took part: Android, Samsung and iPhone have to be tried on the owner's router. Not on the router yet.

# Phase 12 · Package 0.44.0, certificates that renew themselves
Third of the four features ordered on 2026-12-24. Tested with certificates close to their end, a missing clock, a failing renewal and 120 interrupted ones. A local authority, which would end the browser warnings, waits for the owner's decision. Not on the router yet.

# Phase 12 · Package 0.43.0, LuCI from outside
Second of the four features ordered on 2026-12-24, see [REMOTE-ACCESS](docs/REMOTE-ACCESS.md). Tested with real packets between network namespaces, and in the emulated router with the real LuCI, uhttpd and fw4: signed in, saved a setting and switched it off through the tunnel. No real ZeroTier network took part. Not on the router yet.

# Phase 12 · Package 0.42.0, MAC address on the portal
First of four features that the owner ordered on 2026-12-24, see TASKS. Tested with kernel neighbours and Chrome at 360 and 320 pixels. Not on the router yet.

# Phase 12 · Package 0.41.0, page for a new device
Asked for by the owner on 2026-12-24 after connecting a phone to the freshly set up router, see CHANGELOG. Tested with kernel neighbours, the packaged programs and Chrome at 360 pixels. Not on the router yet.

# Phase 12 · Package 0.40.0, second check before the image
Asked for by the owner on 2026-12-23: check everything again, repair, make it lighter and tidier, then build the image. Money and dates were compared with an independent model in 989,770 operations without a difference. A full storage stopped the billing program, see FULL-STORAGE in BUGS. The largest synthetic store, 31 MB, answers every page within 85 ms on the test machine. Not on the router yet.

# Phase 12 · Package 0.39.0, Database page and first image
Asked for by the owner on 2026-12-23: delete backups, clear records from one page, and one .bin file. The image is compared with the official file and started in an emulator, see [IMAGE](docs/IMAGE.md). It has not been written to a real router, and D4 is still running.

# Phase 11 · Package 0.38.2, sign-in over a slow link
On the owner's phone over ZeroTier the sign-in page did nothing: on a slow link its script was cut off after 12 seconds, see SLOW-LINK in BUGS. Reproduced and repaired here, not yet confirmed on the phone.

# Phase 11 · Package 0.38.1, the panel from outside
Through the owner's own ZeroTier network, off by default, see [REMOTE-ACCESS](docs/REMOTE-ACCESS.md). 0.38.0 is on the router, but its buttons for ZeroTier did not work. 0.38.1 repairs them.

# Phase 10 · Package 0.37.0, fewer sign-ins
The owner asked for it after the first evening with the panel: a reload keeps the sign-in, sessions last up to 12 hours of use, and passwords have 6 characters or more. Not on the router yet.

# Phase 11 · Package 0.36.1 on the owner's router
Installed on 2026-12-23 from signed build 51343217743. The panel opens, the records are there, flow offloading is off. Usage is counted there (D1), stage D2 has begun, see [the results](docs/PHASE11.md#results-on-the-owners-router). Package 0.36.2 only makes two texts clearer.

# Phase 11 · Package 0.36.1, unsaved changes in LuCI
The panel makes no change to a configuration while an open LuCI session has unsaved changes to it, see LUCI-UNSAVED in BUGS. Not tested on the owner's router.

# Phase 11 · Package 0.36.0, collecting a bill and approving a device
The controls of v7.3 for daily work now exist in the panel: Collect bill and Pay, search and Approve on Devices, automatic colons in the MAC form. Tested with the packaged worker and Chrome on a disposable machine, not on the owner's router. Earlier devices in the MAC form are left out, see TASKS.

# Phase 11 · Package 0.35.0, reviews before the next router steps
Four reviews (usage and rules, customer page, panel pages, setup and restart) led to the fixes listed in CHANGELOG and BUGS. On the owner's router customers, payment, reversal, deletion and restore worked by the owner's report, see [the results](docs/PHASE11.md#results-on-the-owners-router). Next there is stage D1, which needs the owner's yes. HANDOFF has the state of every part.

# Phase 11 · Package 0.34.0 on the owner's router
The owner installed it after a router reset and a restored router backup, see [the results](docs/PHASE11.md#results-on-the-owners-router). The panel did not start there, also not after a restart: RESTORE-OWNER in BUGS. Package 0.34.1 repairs this at the start of the service. The clean-install guest now has the whole case with OpenWrt's own backup and restore: the switches are on, and installing the signed file through LuCI's helper must start the panel without a restart. The setup page there says "Running at" since 08:31 UTC, with 0.34.1 or with the folder given back by hand. Its link to the panel failed with an error 400, see LUCI-LINK in BUGS. Package 0.34.2 repairs the link, 0.34.3 leads from the setup page to the reason in the log. Neither is on the router yet.

# Phase 10 · The panel in the approved design
Packages 0.33.0 to 0.34.0, see CHANGELOG. host/shell.js holds the menu, icons and page heads, host/arrange.js puts the parts into the pages. Compared by eye with emulator/v7.3 in light and dark at 390 and 1280 pixels. Not taken over because the panel has no real source for it: the pages Router test and Firmware update. host/today.js reads the devices online and today's data for the Overview. The LuCI page keeps LuCI's own look. The owner has not used it on the router yet.

# Phase 11 · First results on the owner's router
Package 0.32.1 was installed by the owner through LuCI on the WR3000S V1. A separate customer Wi-Fi, the certificate, the owner password and the panel with billing work, see [the results](docs/PHASE11.md#results-on-the-owners-router). A payment and its reversal gave the right dates there. Backup and restore, usage, customer page, access by plan, speed limits and everything after a power cut are still untested there. Package 0.32.2 removes the internet side from the network choice, see CHANGELOG. It is not on the router.

# Phase 9 · Signed package for the hardware test
openwrt/offer.sh signs one checked package with a key of its own and packs the public half for LuCI's restore page. Both SDK jobs run it and publish nothing. The workflow offer.yml keeps the result for three days, only when a person starts it from main. The owner started it once, for 0.32.1. No image.

# Phase 9 · Installing the package from LuCI
No package change. The guest now uploads the package through the software page helper of the real image: refused without a signature, installed with one after the public key came through a restore. See docs/BENCH.md. Neither the browser upload itself nor a real router was used. A timing fault in the guest Wi-Fi test is fixed, see TEST-SETTLED in BUGS.

# Phase 9 · Random input for the parsers
Package 0.32.1, see CHANGELOG. libFuzzer with the address and undefined-behaviour sanitizers ran 40 to 60 seconds on the request parsers of the customer page and the panel, both readers of the DHCP lease file, the kernel's device table and the customer search. It found PORTAL-SHORT, see BUGS. After the fix 12 million requests passed. A short run is no proof that nothing is left. The encrypted import and the answers of the router's own tools were not covered. No hardware evidence.

# Phase 10 · Search in all customers
Package 0.32.0, see CHANGELOG. Tested with 300 accounts through the packaged writer, listener and Chrome. One search in 2,000 accounts with 25 receipts and two devices each took about 10 ms on the build machine. The time on the WR3000S is unverified. No hardware evidence.

# Phase 9 · Larger customer networks
Package 0.31.0, see CHANGELOG. The limits are tested with simulated counters and once with 1,024 real nftables counters. Speed and memory with that many devices on the WR3000S are unverified. No hardware evidence.

# Phase 10 · VLAN of the provider
Package 0.30.0, see CHANGELOG. Tested against the stand-in for uci and, in the guest, the real uci. Whether tagged packets leave the WR3000S port is unverified. No hardware evidence.

# Phase 5 · Change customer sockets
Package 0.29.0, see CHANGELOG. Same limits of the evidence as for 0.26.0: settings and the real LuCI are tested, the sockets of a real router are not.

# Phase 9 · Records survive an OpenWrt upgrade
Package 0.28.0, see CHANGELOG. The guest test asks the real sysupgrade script of the image which files it would keep and requires every private file. A real upgrade is not possible in the guest and is unverified. The image of an upgrade does not contain the package, so it has to be installed again afterwards. No hardware evidence.

# Phase 10 · MAC address for the provider
Package 0.27.0, see CHANGELOG. Tested against the stand-in for uci and, in the guest, the real uci. Whether the WR3000S port takes the address, and whether a provider then answers, is unverified. No hardware evidence.

# Phase 5 · Customer network from LuCI
Package 0.26.0, see CHANGELOG. A unit test compares every written setting, and the guest test clicks through the real LuCI and its apply with confirmation. The guest has no netifd, radio or firewall service: that the network really comes up, and that LuCI really goes back after a mistake, is unverified. No hardware evidence. Nothing was changed on the owner's router, and LAN4 there stays as it is unless the owner ticks it.

# Phase 10 · Connection check
Package 0.25.0 adds the check of one device, see CHANGELOG. The tests use a stand-in for the DNS service and never ask a real server. No hardware evidence.

# Phase 10 · Cable or Wi-Fi, and a certificate reminder
Package 0.24.0, see CHANGELOG. The tests use a real kernel bridge with a socket and a stand-in for a radio. How the WR3000S names its ports, and whether its switch chip reports every wired device to the bridge, is unverified. No hardware evidence.

# Phase 5 · First setup from LuCI
Package 0.23.0 adds the setup page in LuCI, see CHANGELOG. The helper is tested with the real certificate, listener and store programs in a namespace. The guest test clicks through the real LuCI of the image: networks, Save & Apply, certificate, code, password and the running panel. No hardware evidence. PR #124 passed 17 of 17 checks at 654487d6f03036a336c481ddd70224214e6f5b4d and was merged as dc4332ddc2191c6a12c09fb3716835951b41b215.

# Phase 9 · Usage by the time of day
Package 0.22.0 records usage in two-hour parts for the last eight days, see CHANGELOG. Local results: the collector suite passed with a simulated clock and with real nftables in a namespace. No hardware evidence.

# Phase 10 · Guest Wi-Fi
Package 0.21.0 adds a Wi-Fi for visitors to the Network page, see CHANGELOG. The tests use a stand-in for uci. The guest uses the real one and lets the real fw4 build and check the rules, but it has no radio and no netifd: whether visitors get an address and stay apart from the other networks on the WR3000S is unverified. No hardware evidence.

# Phase 9 · Fair sharing of the internet line
Package 0.20.0 moves the per-customer HTB queues from the lab into the package, see CHANGELOG. The namespace test measures real TCP streams through real HTB classes: one customer with three connections against one with a single connection, a customer with high priority, personal traffic beside them, repair, a lost line and another program's queue. It is not a test of the WR3000S: its speed, CPU load, hardware offload and a PPPoE line are unverified. No hardware evidence.

# Phase 10 · Wi-Fi radios and separated devices
Package 0.19.0 adds radio settings and device separation to the Network page, see CHANGELOG. Local results are in the pull request. The tests use a stand-in for uci, the guest uses the real one, and neither has a radio. Whether the WR3000S accepts each channel, mode and power, and whether separation works on it, is unverified. No hardware evidence.

# Phase 10 · Notice page opens by itself
Package 0.18.0 leads web requests of blocked devices to the notice page, see CHANGELOG. Local results: baseline, init, portal and access enforcement suites passed with real nftables and forwarded packets in namespaces. No phone has been tested: whether and how each model offers the page needs real devices. No hardware evidence.

# Phase 10 · Router health and usage of all customers
Package 0.17.0 adds health lines to the Overview and a Usage page, see CHANGELOG. Local results: baseline and the billing panel suite passed with real memory, storage and interface counters in a namespace, and synthetic usage records. No hardware evidence.

# Phase 10 · Last seen
Package 0.16.0 shows registered devices that are away, see CHANGELOG. Local results: baseline and the billing panel suite passed with a real kernel neighbour table in a namespace. No hardware evidence.

PR #123 passed 17/17 at 5a159563395ebeac3823a45bee87b99860a03875, including KAHAF_LINE_PASS on the installed package, and merged at d97add2910e9ad7a78db8831052f1b381d5ade81.
PR #125 passed 17/17 at aec6fc5ddffc69e4840455c4a57f4b321a0fedfc, including the customer network through the real LuCI and KAHAF_KEEP_PASS, and merged at f40ec12cbb88e5c8ab0b8cf9d84892747ae5793a. PR #126 passed 17/17 at bfb0b5e3bec30acfc7396ff2a8c338bc1a5320a5 and merged at 81d048567fc379d4d4a4943933dd380c4de4a21b. PR #127 passed 17/17 at b19fe460970f90ee12444cedc2fd2c531bcb26ae and merged at c777a2417be3d85269e630f7da879b10e158a2f0. PR #128 passed 17/17 at 20f98d0a5b3c47fd8fc4870e8966311ac87052fb and merged at 85a64a542163319ad1de295ec13aede642ed91df.

PR #122 passed 17/17 at ba4c4a1e2f2d193fdc93dc4400ef2364a4d30657 and merged at 5632f4871df9ad5c12e1ead83dffb7d00c5216a4.

PR #121 passed 17/17 at 8512cfd7e9dd9c5698303fc5bc1775ef86268470, including the notice rules on the installed package, and merged at 377de240f5ec5651234860234bad4e32f47f9c44.

PR #120 passed 17/17 at 60e80e68f2921756a356d443a9e275bb3fc71c4c and merged at 2b3d3bf65f3a7234e250372cffb16fdfe85d5d54. Main run 51201789268 succeeded.

PR #119 passed 17/17 at 78d477bf5a065e7cba2dc8aaf8432f37ccb76e94, including KAHAF_POLICY_PASS with the mode switch, and merged at 81e9208ef30a038cc8d20ee5ab5f0e00c8465835.

# Phase 11 · Kahaf and plain OpenWrt mode
Package 0.15.0 adds the mode switch as a saved option that the policy and portal services follow, see CHANGELOG. Local results: baseline, init and the billing panel suite passed. The guest must remove and restore the rules (KAHAF_POLICY_PASS). The lab's guarded mode controller (policy/MODES.md) stays out of the package: it needs a queue driver that the package does not have. No hardware evidence.

PR #118 passed 17/17 at 60219df9b31e31acb9b97add2f158455c7d00091 and merged at f770472b50dd112495058009b1b8bfc9d272e522.

# Phase 9 · Delete data usage by date
Package 0.14.0 adds scoped deletion of daily usage, see CHANGELOG. Local results: baseline and the billing panel suite passed, with a stale review, a locked store and a repeated confirmation. The lab's paired traffic cleanup (PAIR_OFFLINE_LAB) stays out of the package. No hardware evidence.

# Phase 10 · Internet connection from the browser
Package 0.13.0 adds the internet connection to the Network page, see CHANGELOG. Local results: baseline, init and the billing panel suite passed with a stand-in for uci and ubus. In the guest the real uci is used and the network reload is recorded. No provider was ever contacted and no live WAN was changed. No hardware evidence.

PR #117 passed 17/17 at 9a120e4cf2e2e0ebc3044019b9a140b9f1702eb6, including KAHAF_CONTROL_PASS with the usage history limit, and merged at 91a4b8f4fb389a8367933812dc89efb3c7eb8383.

# Phase 10 · Portal preview per customer
Package 0.12.0 adds a read-only preview of the customer's portal page and an optional limit for usage history, see CHANGELOG. Local results: baseline, init, storage, traffic, HTTPS and the billing panel suite passed. Several selected customers can be deleted in one step. No hardware evidence.

PR #116 passed 17/17 at 9601ffe01524a21a6ef0fd6b3e76975b3c942a4e and merged at 9988465fa46187f297f428d23307aaba8488ef13. Its first run found a race in tests/panel.py: a late status answer was counted after the clock jump. The test now waits for open requests first.

# Phase 10 · Customer addresses from the browser
PR #115 passed 17/17 at eec68526f5d2d41ce1676ef3b8ca57ede418cc32 (ipv6-evidence after one rerun: package download had hit the job limit) and merged at 59ea1f360bf857cbc0f1776e9ac573a720427226. Package 0.11.0 adds customer DHCP to the Network page, a planned restart to the System page and moves the way back into control/guard.c, see CHANGELOG. Local results: baseline, init and the billing panel suite passed with a stand-in for uci. In the guest the real uci is used and the dnsmasq reload is recorded. No device ever got an address from a changed range, and no real restart was made: the tests record the command. No hardware evidence.

# Phase 10 · Service control from the browser
PR #114 passed 17/17 at b7271a8d3a2ea69e4b61fde45a3cc87703a56019, including KAHAF_POLICY_PASS on the installed package, and merged at a3da0cb5194f5604afd6318d25e42484004c55c2. Package 0.10.0 adds the System and Network pages and their root helper, see CHANGELOG. Local results: init and the billing panel suite passed, with a stand-in for uci and the init scripts. Customer Wi-Fi was never tried on a radio, and the guest records the wifi command instead of running it. The real uci and procd path runs only in clean-install. Require KAHAF_CONTROL_PASS there. No hardware evidence.

# Phase 10 · Access enforcement, record deletion and themes
PR #113 passed 16/16 at 80bbf551ec981c6d343d841e458da8037f03f762, including KAHAF_TRAFFIC_PASS on the installed package, and was merged on 2026-12-22. Package 0.9.0 builds on it, see CHANGELOG. Local results after integration: baseline, init, storage, admin, native, enrollment, HTTPS, report service (with Chrome), billing panel, portal, traffic and policy services passed. Speed limits were measured with TCP in namespaces: 20 Mbit/s gave 18.8 to 20.3, 8 Mbit/s gave 7.5 to 8.1. The policy suite also passed with nftables 1.1.6, the version in OpenWrt 25.12. The traffic and policy tests skipped IPv6 packets and a live flowtable, because the local kernel lacks both. Require all checks on the PR head, including access-policy, and KAHAF_POLICY_PASS in clean-install. The guest checks the nftables table, procd and crash behaviour, not customer packets. No hardware evidence.

# Phase 10 · Overview, traffic, portal and off-router backups
PR #112 passed 14/14 at e1067e6aef64c0d6856fcbc653de64b00b6dced8 and merged at aa134a5439ac36436aa5f6af018a8a73d6853c0a. Main run 51149746041 passed 12/12. Package 0.8.0 adds four parts, see CHANGELOG. Local results after integration: baseline, init, storage, admin, native, HTTPS, report service (with Chrome), billing panel, portal service and traffic service passed. The traffic test skipped its IPv6 and live flowtable cases, because the local kernel lacks both. The SDK build, the installed-package guest (KAHAF_BILLING_PASS and KAHAF_TRAFFIC_PASS) and IPv6 run only in Actions. Require all checks on the PR head, including customer-portal and traffic-collector. No hardware evidence.

# Phase 11 · Rotating billing backups
PR #111 passed 14/14 at 9eb7d9d2bfecc6b7c5036e82fa5c536751a19124, including KAHAF_BILLING_PASS from the installed APK, and merged at 4bc8fff72e57a070de9392929d2154abeecbd403. Check main run 51140512430. This batch adds backups and restore to the packaged writer. Local storage, panel and existing browser suites passed. Require billing (gcc, clang), billing-panel, filogic and clean-install on the PR head. Process interruption was tested. Power loss and flash wear were not.

# Phase 10 · Packaged billing writer
Main 0b35b4bafc06ce2dd8533a46c534a1a6b722a076 passed 11/11 in 51131056554. Audit result: up to #110 the APK contained only a read-only customer panel. Every write path was confined to lab builds. This batch packages the reviewed writer as an opt-in service on the existing store. See the [delivery matrix](docs/REQUIREMENTS.md#delivery-matrix). Local results: baseline, native, admin, HTTPS, report service (release, sanitizer and Chrome) and the new tests/billing_panel.sh passed. The local machine has no IPv6 or QEMU. Require billing-panel, clean-install (KAHAF_BILLING_PASS) and filogic on the PR head. No hardware evidence.

# Phase 11 · Target verification outstanding
The isolated checks for #102, #103, #104, #105 and #106 passed. See [evidence and scope](docs/PHASE11.md). #104 merged at 9e2d935d527b31453d77e836c3a5dd56315f39aa. Do not ship the lab listeners. No board approval, live change, flash or hardware result. Verify the most recent main push separately before starting more work.

# Phase 11 · Supervised management controls
PR #102 passed all 11 checks and both SDK jobs, with three observed two-minute leases and eight unique IPv6 challenges. #103 browser job 157682410090 passed the dedicated English control flow including rollback and restart. The next guest test requires isolated TLS origins and two further evidence exchanges. See #104 for offline release checks. No hardware evidence.

# Phase 11 · Live expiry
Main #101 at 2eef0e4d56f37f2523053506a103c80806093f21 passed 11/11 in 51065789272. Local baseline and expiry helper compilation passed. Verify the three actual acquisitions and eight replies in guest-durability. Forwarding stays off.

# Phase 11 · Reacquisition under closed ingress
PR #98 main 51062906770 passed 11/11. PR #99 passed 11/11 in 51063160155, English panel and Bengali delivery checked on both adapters. Main run 51064056758. PR #100 passed 11/11 in 51063381486 and merged at 56cb6f5393d357be26df481357bbfb8fd972b92a, main run 51064252804. Local baseline and native probes passed. Require a second DHCP ACK and new IPv6 exchange in guest-durability. No physical verification.

# Phase 11 · Loss of the DHCP producer
PR #98 merged at f1e6b597eba884f31b07a8f58603eb328bd72286 after 11/11 in 51061674584 and both SDK jobs in 51061674579. Guest observed a 600 second DHCP lease and five SLAAC exchanges. Explicit IPv6 source binding and independent reply checks passed. Review main 51062906770. The added source loss case requires guest-durability. No live forwarding.

# Phase 11 · Guest DHCP and SLAAC
PR #97 main ae5af8f1f90d9f9145c7458e2448c2cb40aa927a passed 11/11 in 51041064371. Local baseline, native builds, shell and Python syntax passed. Require hosted guest evidence. No live activation.

# Phase 11 · Management continuity during mode failure
PR #95 main passed 11/11 in 51038349496. PR #96 passed 11/11 in 51038513366, merged at 992f74c9be951183fdfdc4ab4c5b71fb60463fd6. Verify main run 51039378719. Local syntax and baseline passed. Require authenticated HTTPS continuity in guest-durability. No target or deployment changes.

# Phase 11 · Supervised evidence check
PR #94 main 51037384262 passed 11/11. PR #95 passed 11/11 in 51037518569 and merged at ef1c9e26868905771f30aa4d43a1b07668688bd5. Check main run 51038349496. Local builds and baseline passed. Require the supervised binding marker in guest-durability. No target or live feed changes.

# Phase 11 · Guarded restart on the shared bridge
PR #94 passed 11/11 in 51036516464. Mode PID 906 restarted as 961. Merge 3cc0c1378c37c9c16e97eb36f0c8e7399750c500, main run 51037384262. Local controller protocol and baseline passed. Require customer-policy kernel checks for the bridge. No physical verification.

# Phase 11 · Isolated procd mode service
PR #93 merged at 6ca016b911074da65a4347abdca05832b29a1d39. Main 51033518907 passed 11/11. Local baseline, shell syntax and guest probe compilation passed. Require guest-durability evidence. No production service or physical device tests.

# Phase 11 · Private authenticated mode socket
PR #91 main passed 11/11 in 51031335803. PR #92 passed 11/11 in 51031458572. Confirmed both mode cuts and seven-cut guest recovery. Merge 6713dec0c45a512ba21381ad43686df467131512, main run 51032362292. Private worker compiled locally and baseline passed. Local SOCK_SEQPACKET unavailable. Require both hosted socket markers per compiler and native ARM64. No installed service or hardware test.

# Phase 11 · Durable mode selection
PR #90 main passed 11/11 in 51029956364. PR #91 passed 11/11 in 51030451179, including release and sanitizer markers on GCC, Clang and native ARM64 and authenticated queue rollback. Merge 9a4f55f839759b2d2aa527c8c5cb134700dbe5a0. Check main run 51031335803. The new mode disk tests passed both process cuts locally. Require guest-durability evidence for VM restart. No physical power-loss evidence or target verification.

# Phase 11 · Authenticated mode control
PR #90 passed 11/11 in 51029111357 and merged at c8dc38de3877fd3b3bf271ad4e43dce9e4ced8d7. Main run 51029956364. Confirmed portal refusal, both established sockets, successor caps, withdrawal and refreshed recovery on the PR. Local GCC release and driver protocol passed. Local LeakSanitizer could not run under ptrace. Require hosted admin and customer-policy checks. No installed selector or hardware changes.

# Phase 11 · Shared TCP and portal transitions
PR #89 merged at d3e7e8f5bf22a59a3f2a6074b01ede4a9d5fc4eb. Main run 51022880016 passed 11/11. Local baseline and syntax passed. Require hosted namespace checks for the new combined tests. No hardware evidence.

# Phase 11 · Shared-interface rate suspension and restore
PR #87 main passed 11/11 in 51020553880. PR #88 passed 11/11 in 51020756708 and merged at 2d26c5193d8d84c3c3c39ada06dddb74bf9860a3. UDP drop counts and repeated switches passed. Local C generation confirms the original shared 2 Mbps upload and 4 Mbps download queues. Require hosted kernel measurements. No production selector or hardware verification.

# Phase 11 · UDP return path across mode changes
PR #87 passed 11/11 in 51019708439 and merged at 015bd819feebdd6eba1c05132a86e5678b6d23f8. Both TCP senders received resets for revoked flows. Protected listener and billing checks passed. Require the isolated kernel job for UDP results. No live policy changes.

# Phase 11 · Established flows across policy changes
PR #86 main d3fcf943c30cfeb0c7655f466e99664e7ee0346f passed 11/11 in 51016595293. The next forwarding fixture holds both TCP endpoints through real registry decision replay, mode changes and a rejected transaction. Local record generation passed. Network namespaces are unavailable locally. Require the customer-policy marker on this head. No production mode selector or hardware claim.

# Phase 11 · Dual-stack mode transition lab
PR #84 main passed 11/11 in 51014580410. PR #85 passed 11/11 in 51014761791 and merged at d896d72713085ab6f0a8b273377777ae3945aa05. All five guest cuts, payment replay, orphan rejection and rollback passed. Mode fixture generation passed locally. Require customer-policy for kernel enforcement evidence. This test does not implement a production mode selector.

# Phase 11 · Scoped publication and rollback across restarts
PR #83 main 51013531331 passed 11/11. PR #84 passed 11/11 in 51013829617 and merged at 1ddb0cd5b951590c712472cfb8b08d4f2a870cac. The guest preserved the receipt and original usage. The extended five-cut harness passed the three paired process cuts locally. Require guest CI for all five VM exits. Physical testing remains gated.

# Phase 11 · Single-use scoped traffic staging
PR #82 main passed 11/11 in 51012511904. PR #83 passed 11/11 in 51012799842 and merged at 6b55f95f950cafa0a41a1f6d9335df17f3ed750b. Local release fixtures passed for scoped paired staging, source locks, fresh review and receipt preservation. Require guest-durability for emulated restart evidence. The offline candidate never becomes the active database.

# Phase 11 · Isolated retained traffic
PR #82 passed 13/13 (51011149278 and 51011149322) and merged at 8dac2b03b73f2009285c6e109f77c64da5eb20e0. Both Bengali panels, exact totals, stale session and external write rejection passed. The offline retained-history release fixture passed locally, including process interruption and retry. LeakSanitizer under local ptrace remains unavailable. Verify hosted sanitizer and ARM64 results on the branch. No active cleanup or deployment.

# Phase 11 · Authenticated traffic impact
PR #81 main 52a3e342d0cda468c8cac5f2990bc23a62c61b9b passed 11/11 in run 51009226380. Both report listeners now expose read-only review in the isolated lab. Baseline and release compilation passed locally. The local service could not start its socket. Require hosted socket, browser, native and SDK checks for this head.

# Phase 11 · Read-only traffic cleanup impact
PR #80 merged at d3f1cf4acd0ff27328730c2bc67add73b6eb35ef after 11/11 checks. The guest recovered after three abrupt exits, including an interrupted paired publication. Local release tests passed for native scoped impact. Local LeakSanitizer could not run under ptrace. Require hosted compiler and ARM64 results on this head. Browser integration and actual cleanup remain open.

# Phase 11 · Paired storage across guest restart
PR #78 main run 51005170671 passed 11/11. PR #79 passed 11/11 in run 51005489954 and merged at ab7e2a07b3a864f75d5fddc8d2b782fc1ae116b3. The customer-policy job verified real ENOSPC and retry in the private 4 MiB tmpfs. The paired restart fixture passed locally as a Linux process test. Require the guest-durability marker on the current head to claim an emulated restart. No physical board or flash verification.

# Phase 11 · Private storage preflight
PR #77 main run 51004305316 passed 11/11. PR #78 passed 11 checks in run 51004516136 and merged at caa679caab051263b044fa40ec4984e5f6ab58bb. The capacity gate now checks private source files, destination collisions, available blocks, inode capacity when reported and the process file-size limit. Verify both compiler jobs and both read-only reports. A separate private tmpfs exercise requires hosted customer-policy because unshare is unavailable locally. No physical router, filesystem saturation or firmware evidence.

# Phase 11 · Interrupted paired staging
PR #76 main run 51003063857 passed 11/11. PR #77 merged at a1737233981dfbca735b59c0c1eb20faf2f8cc62 after all 11 PR checks in 51003629668. Both compilers passed offline staging and rollback twice. The next disposable batch exercises a kernel file-size restriction and process exits at two staging boundaries. Local baseline and SQLite tests passed. Verify latest billing and OpenWrt jobs before acceptance.

# Phase 11 · Offline paired recovery rehearsal
PR #76 merged at 4b64ebdb5a8466398b8c5f8bf45f7ca83620d700 after 13 successful checks in 50972771261 and 50972771160. The isolated report remains read-only. The new offline-only test build stages a single reviewed pair, rejects changed inputs and exercises rollback after process exit. Local baseline and targeted Linux SQLite tests passed. Confirm both compiler jobs on the latest head. Physical storage, power loss and actual installation remain unverified.

# Phase 11 · Read-only paired reports
#75 merged at de468a0e631f8b8391df0aa08463fa2c6102b04c. PR run 50970359829 and main run 50971025304 each passed 11 checks. Continued da0034e on phase-11/paired-report. Added the private paired snapshot fixture, permission and sidecar rechecks, worker lifecycle and both browser transport checks. Local baseline and direct snapshot passed with temporary SQLite headers. Socket calls are unavailable locally. Require hosted checks before merge. No activation or installed routes.

# Phase 11 · Paired impact
PR #73 main run 50968861517 passed all 11 checks after the cancelled customer-policy package download was retried. PR #74 passed all 11 checks in 50969032451 and merged at 5013236f481a8af2ba01d656d5bc605b3695bf74. This lab batch reviews billing and daily traffic under shared read locks. Verify the exact paired impact markers on the latest commit.

## Paired snapshot
PR #72 passed all 11 main checks (50968143904). PR #73 passed all 11 PR checks (50968282005) and merged at 4a46c6fbb1f7879965dc5c3c8b90bbfb8e53f9fc. The paired lab coordinator guards the billing store while capturing daily traffic and publishes the two files together. Confirm both compiler jobs for the active SHA. This is a private library, separate from the payment-only browser slot.

## Separate traffic history
PR #71 passed 13 PR checks and 11 on main (50963312096). PR #72 passed 13 checks across runs 50967339439 and 50967339575 and merged at a1d0e67a5733cf9dcf281e59ac7805b139760656. The separate usage checkpoint copies committed daily rows only to an empty private store. Verify the billing compiler jobs. No combined backup or live counter installation.

## Recovery scope and rollback rehearsal
This batch follows PR #71. Check the latest Actions on both PRs. It adds portal-aware review, explicit cancellation, restart rejection of outstanding handles and a test-only directory exchange exercise. The usage database, credentials, permissions and network state remain outside ledger recovery.

## Authenticated recovery review
PR #70 passed 13 checks before merge and 11 checks on main (84484d928d80d3f4177a87ec630415f7c57cdbca, run 50963312096). The current private lab batch adds an impact review, stale-file checks and Bengali backup controls in the isolated payment listeners. Verify both browser transports and the SDK jobs on the latest PR head. No installed backup service or activation.

## Private ledger recovery
PR #69 merged at a3fe6f2897ff6f5b67d71e429dfe4452bfdedb92. PR run 50960958519 and main run 50961577186 passed 11/11. This batch adds separate native snapshots and recovery to a fresh directory for trusted disposable billing stores. Run GCC and Clang in release and sanitizer modes. Browser export, uploaded archives, live replacement and hardware are outside this checkpoint.

## Phase 10 · Shaping lab
## IPv6 producer restart
PR #68 merged at fbe564c399db949a24c2a7f16f03d8528d2ad521. PR run 50959648510 and main run 50960263050 both passed all 11 checks. The restart batch adds a private SQLite sequence fence, interruption tests and fresh revalidation of unaffected bindings. See customer-policy on the PR head for verification.

## Independent IPv6 lifetime
PR #67 merged at e070bcb301d1f397ac891a6ecb873eb79c5b5a9f with 11 passing checks on main (50957982101). The next isolated batch exercises timer-driven IPv6 withdrawal and reauthorization with continuing IPv4. Check customer-policy on the latest SHA for results.

## Dynamic neighbor turnover
PR #66 merged at 3d5c674ca9ac0b17a684625e865a4048ddd83bf7. All 11 main checks passed in run 50893504462. IPv4 and IPv6 TCP delivered 5.822 Mbps before reassignment and 3.923 and 3.849 Mbps after. The next batch replaces temporary static neighbor pins in the isolated lab and verifies ten additional outcomes. Check the current PR and customer-policy logs for acceptance. No installed changes or hardware tests.

# Phase 10 · Established downloads across reassignment
PR #65 merged at 8832df97899517f52d87326fbc62278fece2c7b6 with all 11 main checks passing. The next lab batch exercises IPv4 NAT and routed IPv6 TCP downloads across a guarded ownership change. Local v7.3 baseline and syntax checks passed. Verify the customer-policy markers and all checks on the actual PR head. The workspace denies netlink and lacks SQLite development headers. No physical tests, deployments or installed policy changes.

# Phase 10 · Lease-file monitoring and UDP return traffic
After #64 at 5d25cc8d2038fb106349c9e2dc24604d5a0c52b9 the lab reads a private lease file at startup, on timer deadlines and at 200 ms intervals. Local baseline and renewal fixture passed after switching expiry checks to clock_gettime. The namespace harness retires the old IPv4 conntrack mappings and checks dynamic ARP, stale replies and new-owner downloads. See customer-policy for network results. No installed daemon or physical changes.

# Phase 10 · DHCP deadlines and address reuse
After #63 at bba32039c55290a367d2e165bb50a4c21b3c1776, the Linux lab uses an absolute timerfd deadline, rearms on renewal and regenerates the guarded replacement on expiry. The reuse test keeps the former station sending while the surviving account takes the address. Local baseline, timed fixture and comparison with the deterministic batch passed with temporary SQLite headers. Check customer-policy for UDP measurements. Snapshots are fixture-driven and the return neighbor is pinned for the duplicate-IP window. Installed monitoring, guest shaping and hardware offload remain unverified.

# Phase 10 · Lease turnover under load
After #62 at 8b2d6de19436b527176b4dbb1f6da6618e2f1cc9, rebuild the lab classifier and queues from current dual-stack evidence. Exercise expiration during continuous uploads, removal of the retired class, survivor rate change and independent personal and management paths. Local baseline and C fixture passed using temporary SQLite headers. See customer-policy for network evidence. The fixture advances a controlled lease clock and explicitly applies the update. Automatic scheduling, guest tc and hardware offload remain open.

# Phase 10 · Concurrent authenticated portal HTTP lab
After #61 at 77d1b0ac7ce8f55a0206624bdec83e0f76de9bea, exercise actual private payment worker review and confirmation while a customer HTTP listener is serving verified stations. Distinct Unix identities and private directories prevent cross-reading credentials and ledgers. The lab orchestrator explicitly transfers the settings frame. Verify stale HTTP token rejection, current grace acknowledgment, replay, expiry, free bypass and acknowledgment persistence after listener restart. Automatic production publication is not implemented.

# Phase 10 · Settings-only publication lab
After #60 at c25b4e59868951fd00bad27b619c3f7f6a118812, add an explicit trusted laboratory bridge transferring only the validated settings revision and payload. Independent stores remain isolated. Test concurrent source commit/export and customer render/import, stale and malformed frames, repeat delivery and acknowledgment invalidation. This is manual lab publication, not a running production supervisor. Next exercise publication from the actual authenticated writer and customer HTTP listener simultaneously.

# Phase 10 · Browser portal editing and delivery
After #59 at 307a3e57b5d0ac52a0c7e865450d9cda6be26070, both isolated admin transports expose portal review. The Bengali editor previews templates before confirmation. A sequential test passes the closed disposable ledger to the customer renderer. Local baseline, pipe, core, admin and browser builds passed with temporary SQLite headers and leak detection disabled. See Actions for browser, network and SDK checks. Concurrent publication remains unverified.

# Phase 10 · Customer delivery and private admin review
Storage merged in #58 at 510bd44906888458fbd699063018c8f0d27b6446. Customer notices now read saved settings. The private payment lab worker accepts authenticated review and confirmation. Local baseline, portal pipe, admin and core checks passed using temporary SQLite declarations with leak detection disabled. Local socket restrictions leave integration checks to Actions. Labs still use separate stores. No deployment.

# Phase 10 · Portal preference storage
PR #57 merged at fb9b4d3daf5a6e672e90797116033cc34f04f1e4 after 11 successful checks including station isolation. Portal settings now have a versioned store, atomic updates, validated templates and multiline rendering. Local baseline and release/sanitizer admin checks passed using temporary SQLite declarations with leak detection disabled. The customer HTTP worker still uses defaults. No physical or installed changes.

# Phase 10 · Direct customer HTTP lab
PR #56 merged at d8c6925c9bad8e1a3b4bf8057e8fc6a8bb46b2a6 after 13 checks. Its head d78fa7962260b136b7abab5d9cb870ec14eabe7d passed native portal transitions and the Chrome 360px privacy marker. A new separate lab listener queries the C worker over private pipes. Local worker and acknowledgment checks passed with temporary SQLite declarations. Require the forwarded namespace suite before accepting network isolation. No installed server, live changes, automatic captive detection or TLS interception.

# Phase 10 · Customer billing notices
PR #55 merged at 5ec67443e0326d388093b564a3caf47163226555 after 11 checks on 0fe40f1051d55d0cad5f36835ce5b650bd420bda. Linux delivered 1.91 Mbps through NAT, 2.86 up and 5.71 down after refresh. FQ-CoDel delivered 451000 and 443000 bytes after upload renewal. The test guest reported no tc executable and no observed HTB, flower or FQ-CoDel modules. No hardware or production results.

The new portal library resolves trusted lease evidence, reads actual active registry and ledger state and renders Bengali HTML. Local disposable database tests passed with temporary SQLite declarations and leak checks disabled. Chrome checks target rendered output. The customer-facing listener, trusted ingress acquisition, configurable admin preferences, automatic detection and production deployment remain open.

# Phase 10 · Pre-NAT shaping
The bounded FIFO restored prompt replies but starved one stream. FQ-CoDel with bounded flow and packet counts is under test. The lab needs sch_fq_codel in addition to HTB and flower.
The pinned guest reported tc absent and HTB and flower modules unobserved. Linux traffic evidence cannot establish guest or hardware support. Bound lab leaf queues after the post-load probe failed on 7940a4d.
The refresh test changes approved station MAC, lease snapshot and rates under a customer-only guard. A partial queue installation must remain closed until both trees and the validated replacement are ready. Hosted results pending.
PR #54 merged at 4c2f5625e5e37b0c9f50b650d1d82985e83f0f2f after 11 checks. It exercised three independent stations in Linux. With the first owner preferred, the two streams delivered 901000 and 295000 payload bytes. Reversing priorities yielded 301000 and 883000 bytes. ARM64 bootstrap passed. The next batch verifies translated uploads and records available traffic-control components inside the pinned OpenWrt test guest. No physical verification or packaged enforcement.

# Phase 10 · Shaping identity and contention
PR #53 merged at afd55d3b95559feb35a3883c946973bb7b2e71aa after all 13 checks passed. Its head 982c97c6aa2db9d087b75bd706734815b1f13675 passed both browser flows and the initial isolated rate test. Measured UDP payload was 1.90 Mbps up and 3.79 Mbps down with 2/4 Mbps caps. The uncapped and restored paths both carried 16 Mbps. Those results used address aliases. The following tests require separate stations, independent address evidence and reversal of competing priorities. No physical traffic has been tested.

# Phase 10 · Plan and access review
PR #52 merged at 6823d54714e71e76f35d022ea8ddbd12dcd05acc after 13 checks on 0df3f346c2eedebf9638709fc8e18a7a0a0007d0. Both device browser markers and the socket crash test passed. This batch adds authenticated lab plan changes with preserved credit and immutable history plus independent, reviewed download, upload and priority settings. The isolated Linux test now compiles and exercises dual-stack HTB classes. Hosted traffic verification pending. No live packet shaping. Local storage, admin, sanitizer and baseline checks passed with temporary SQLite declarations and leak checks disabled. Native listener compilation succeeded. Hosted integration is required before merge. No live access changes.

# Phase 10 · Reviewed device bindings
PR #51 merged at 2ca4a956b9c3a43b2e78b5b1b62b9ef7b96d3c75 after 13 checks on 60ef24581030f8060b8d7fd84ef646cfbb7391bc including both enrollment markers. Device review is implemented in the disposable payment lab, pending hosted verification. Local baseline, release and sanitized admin tests, native listener build and report core passed using temporary SQLite declarations and leak detection disabled. Local Unix SOCK_SEQPACKET creation returned EPERM. Require hosted socket, browser, guest and SDK results. No physical verification.

# Phase 10y–10z · Customer review and enrollment checkpoint
PR #50 merged at df89ad1fc7982b2f98fb564417b01e1d2a8c9d7c after all 13 checks passed on ba1f35872322ba5a29736e890c345cd67dbc1d3c. Isolated native worker and two browser transports now have code for reviewed creation and profile-only edits. Local baseline, syntax, native listener compilation, admin tests and core service checks passed with temporary SQLite declarations and local leak checks disabled. Require the latest hosted results including both Chrome enrollment markers before accepting the branch. Existing plan edits, binding UI, production enablement and physical checks are still open.

# Phase 10v–10x · Receipt methods, references and search
PR #49 merged at 9cb7d36f4b56b9761c6d20f6aba73367e13acec4 with all 13 checks passing. Added atomic payment notes and cross-page search to the payment lab. Local baseline, storage, admin, collection, core reports, script syntax and listener build passed. Confirm both Chrome payment method markers and SDK checks in Actions. No automatic collection or installed payment routes. Hardware verification is outstanding.

# Phase 10s–10u · Monthly collections and receipts
PR #48 merged at 36067078f9f5405d69d04a367806ce382ad80472 after all 13 checks including Bengali confirmation and dropped-response recovery. Added current-month net collections, active credit, free and due account counts, and bounded receipt walks to the isolated payment lab. Local baseline, release and sanitizer collection tests, report core, codecs and listener compilation passed. Hosted browser, guest and SDK evidence belongs to the latest PR head. No installed changes to routing or customer data. Historical method and reference are not yet captured.

# Phase 10p–10r · Isolated browser payment review
PR #47 merged at 4cac82ed23ef11f3f8faa80717b9cab00899290d after 13/13 checks. Added Bengali review, month shortcuts, confirmation, corrections, reversals and uncertain-delivery reconciliation to two loopback transports. Local baseline, script syntax and native build checks passed. Require both payment browser markers, Linux and SDK suites at the remote head. Methods, references, full collection list, deployment and hardware remain open.

# Phase 10l–10o · Reviewed payments in a disposable writer
PR #46 merged at 781214e23357c656702ca35c0811de7c11155c85 after all 13 jobs including both SDK jobs. Separate private writer with authenticated review, single-use confirmation, durable conflict checks and restart tests. Local baseline, storage, admin and core report tests passed using system SQLite with temporary declarations and leak detection off. Require hosted socket, sanitizers and SDK results at the PR head. No browser payments or installed writer.

# Phase 10h–10k · Isolated billing reads and previews
PR #45 merged at 36042ac1f2ce0e053cf03aebd76d8c776cf05bfe after 11/11 checks including both Chrome chart markers. Added read-only billing history, current credit, file identity checks and revision-aware amount/month previews. Local baseline, JS/Python syntax, native panel build and codec checks passed. Hosted Linux, browser, OpenWrt and SDK results belong to the PR head. No payment posting, installed routes or hardware verification.

# Phase 10e–10g · Traffic navigation and charts
Based on device identity PR #44 at ffa7e6775f7490c10c769c3fb40b6281b3974070. Both Chrome binding checks passed. Added offset navigation, exact GB rounding, cumulative charts and page reconciliation in the isolated panel. Local tests/check.sh passed. Verify both range navigation markers in the PR workflow. No hourly estimates, package enablement or live changes.

# Phase 10c–10d · Registered devices and historical usage
PR #43 merged at af9a8b168249f6be088649295b5c9765308dd189 after all 11 checks including both Chrome timeline markers. The isolated panel now resolves current bindings by exact customer and device ID and opens history from registered MACs. See the PR checks for Chrome, guest and SDK evidence. No deployed report endpoint or router changes.

# Phase 10b · Device usage timelines
PR #42 merged at 9176f2d57ee29076d10baa0ab8bb10cddde48ded. The isolated reports panel supports selecting a historical device and viewing its scoped timeline. Local baseline and syntax checks passed. Hosted Chrome runs both transports. No production report route or router changes.

# Phase 10a · Customer directory search
PR #41 merged at 8bff69157fd67e1722b4a937900facc9ffc16b48. The shared read-only panel supports name, ID, phone, MAC and status filtering. Local baseline, JS syntax and two fixture sizes passed. Verify hosted Chrome, guest and both SDK jobs. No emulator or live network changes.

# Phase 09z · Raw meter ingestion
PR #40 merged at a10c3d995aab5b95a1b83bd96844e82ce55574c3. The shared IPv6 lab streams cumulative nftables readings to an unprivileged host writer. The test uses a fixed Dhaka boundary and two known bindings. Baseline and release/sanitized rollup tests passed locally using temporary SQLite declarations and leak checks off. No router deployment.

# Phase 09y · supervised report worker
PR #39 merged at 5d966cb1ce58a470b3bec51f0b5907f2cfa3478a after all eleven checks passed. The disposable HTTPS guest now uses OpenWrt procd to supervise the report reader and listener. Local baseline, syntax and static probe compilation passed. Verify guest-durability logs for respawn and clean shutdown. No changes to installed services.

# Phase 09x · persistent report ledger
PR #38 merged at 74b4cf2cb08edcf191f2a008dd5b8217e3e1c834. Scheduler captures feed the report fixture through a versioned store. Local baseline, release and sanitizer core checks passed with temporary SQLite declarations and leak detection disabled. Hosted checks cover sockets and ARM64. The package and hardware are unchanged.

# Phase 09w · isolated management HTTPS
PR #37 merged at 3525eb236daf20bd4ef20d6f1d5d42241f4056b9. The report lab now combines a native TLS listener, private worker and separate management/customer links in a disposable ARM64 OpenWrt guest. Local baseline and static builds passed on x86. Verify the guest markers and SDK checks on the PR. No installed usage route or physical router change.

# Phase 09v · native report adapter
PR #36 merged at 46550313f1bfb821b5cc9dcfe4b6286f489495f6. Lab-only native HTTPS and diskless OpenWrt probes share the directory ticket with usage reports. Local baseline and direct tests used temporary SQLite declarations with leak detection disabled. The local sandbox denied Unix socket creation. Require hosted Chrome, guest and all eleven jobs. No APK enablement or hardware changes.

# Phase 09u · private reports in OpenWrt
PR #35 merged at 7a5a1a18c299bd1961fe5d3ded21ba86f6d8559e. The guest-durability job now boots a separate diskless ARM64 VM for the private report protocol. Local baseline, probe compilation and direct release/sanitizer checks passed with temporary SQLite declarations and leak checks disabled. Require REPORT_GUEST_PASS on hosted ARM64. No installed panel, hardware or network changes.

# Phase 09t · browser usage reports
PR #34 merged at fbc694577f5f6cb584df1a3ca9edcdb3a5ffc5d1. An opt-in host HTTPS harness uses one report worker for login, directory, device and traffic pages. Local baseline and release/sanitized handler checks passed with temporary SQLite declarations and leak detection disabled. Local SOCK_SEQPACKET bind returned EPERM. Check hosted https and all eleven jobs at HEAD. No package, firmware or hardware change.

# Phase 09s · private usage report service
PR #33 merged at 375a1e7c3fb94c215c83a90a5ff4497172f3f1c3. The isolated C worker serves authenticated device and chart pages over a private Unix socket. A host adapter preserves exact IDs and byte counters. Local release and sanitizer handler tests passed with temporary SQLite declarations and local leak detection off. The local sandbox denied SOCK_SEQPACKET. Check the hosted socket runs under GCC, Clang and ARM64 at HEAD. No production listener, package, browser route or hardware changes.

# Phase 09r · paginated device usage
PR #32 merged at 0450fe53f10f0d1e9751c792c0a57e6e7ae9efd3. Read-only C pages return at most 16 historical devices and reconcile both byte directions for every elapsed Dhaka day. A changed ledger invalidates a walk. Local release and sanitizer checks passed with temporary SQLite declarations and local leak checks off. Verify all eleven jobs at HEAD. No UI, production service, package or hardware changes.

# Phase 09q · read-only traffic reports
PR #31 merged at 6da516e3400a6b24e5293702d064c607927dc99e. Native host code reports daily, Monday-based weekly, monthly and yearly totals with scoped evidence flags. Local release and sanitizer checks passed, including 120 v7.3 period comparisons, a 366-day year and two separate owners. Local builds use temporary SQLite declarations and leak checks off. Verify all eleven jobs at HEAD. No UI, production service, package or hardware changes.

# Phase 09p · usage stream retirement
PR #30 merged at cc5a40a89fee351dcca69ddf0be54882b71a5a00. A final capture can now close a device stream. Previously validated batches survive MAC reassignment using the original registry audit version. Missing final readings and overdue Dhaka boundaries are reported through the C lab API. Local release and sanitizer suites passed with temporary SQLite declarations and local leak checks off. Verify all eleven jobs at HEAD. No production, UI, package or hardware changes.

# Phase 09o · scheduled usage and crash recovery
USAGE-04 was reproduced locally. The blocking scheduler now uses the same precise realtime clock for both deadline reads. The release and sanitized wakeup regressions passed.
PR #29 merged at 54d658dcea4efa66da192c9b7bdc8f9b55839bb9. A host scheduler queues one validated batch, retries it on restart and requires exact Dhaka midnight evidence. A forced final reading precedes controlled MAC replacement. Local GCC release and sanitizer tests passed with a temporary SQLite header and leak checks off. Check all eleven hosted jobs at HEAD. No production worker, package, network or hardware changes.

# Phase 09n · registry-backed counter continuity
The first shared-ipv6 run missed the IPv4 TCP stale-reply counter. Separate TCP pairs now exercise grant loss and handover. See LAB-12.
PR #28 merged at 54663f601718089a4cd45ff1f7bf288efdf479f2. A host collector verifies registry ownership and binding versions, preserves cursors across process restarts and closes intervals at Dhaka midnight. Local release and sanitizer runs passed with a temporary SQLite header and local leak checks off. Check all eleven hosted jobs at the new head. Input epochs, timestamps and sampling remain lab-controlled. No deployment or package changes.

# Phase 09m · daily usage lab
PR #27 merged at 97f23a94f54b73885b34d24894cce628225f6853. The isolated SQLite collector commits per-binding cursors and device and account totals together. Local GCC release and sanitizer checks cover resets, replay, locks and interrupted writes. Verify all eleven hosted jobs at the PR head. The guest supplies measurements to the host. No package, production database or hardware changes.

# Phase 09l · usage counters and grant boundaries
PR #26 merged at 39fd5e59c8c2a256180bec4446558a3dbca51a3a. Added a C usage accumulator, per-station lab counters, new-flow mark collision probes and fresh-boot recovery after exhaustion. Local baseline, allocator, usage and grant sanitizers, billing, registry, storage, admin and process cuts passed with temporary SQLite declarations and leak detection off under ptrace. Verify eleven hosted jobs at HEAD. No production deployment.

# Phase 09k · restart and mark coexistence lab
PR #25 merged at 0c6eb812fcfeaa6b267b4ee4214eb9d8534dc6b3. A boot-local C allocator, supervised test grant worker, masked connection marks and idle UDP reuse probes extend the 09j VM. Local baseline, allocator and grant sanitizers, billing, registry, storage, admin and process cuts passed with temporary SQLite declarations and leak detection off under ptrace. Verify all eleven hosted jobs at HEAD. No production deployment.

# Phase 09j · permitted address reuse
PR #24 merged at fac668b18ea01fd958f2bdaa04da9e3d445eafe6. The isolated lab tests old flow rejection during an allowed-to-allowed transfer and concurrent DHCPv6 leases. Local baseline, billing, storage, registry, admin, process cuts and grant sanitizers passed with temporary SQLite declarations and leak checks disabled under ptrace. Confirm all eleven hosted checks at HEAD. No APK or hardware changes.

# Phase 09i · shared IPv6 forwarding
PR #23 merged at a893517d2dd386d80c79ae6785f8b8142d889131. A test-only ARM64 guest joins trusted SLAAC inventory to registry decisions on one shared bridge. Local baseline, grant sanitizer, billing, registry, storage, admin and process cuts passed using temporary SQLite declarations and local leak checks off under ptrace. Check eleven hosted jobs for the latest evidence. No APK or hardware changes.

# Phase 09h · guest durability and downstream observations
PR #22 merged at 6022f36f18e85988d9cc896f55f4e6bc950d33f9. PR #23 adds a private disk and an IPv6 observation guest. [ARM64 disk run at 325f268](https://github.com/devtanvirul/Kahaf-OS/actions/runs/50724529700/job/156524174782) recovered the hot journal after two full VM kills. Local baseline, process cuts, registry, billing, storage and admin passed with temporary SQLite declarations and leak detection off under ptrace. Confirm ten checks on the final commit. No APK, network or hardware changes outside isolated tests.

# Phase 09g · cold boot lab
PR #21 merged at 2754651187c33acdc4b64fb4ba3249eb42598987. The lab now carries synthetic leases between distinct ARM64 guests and reloads the host SQLite fixture. See docs/TESTING.md for the evidence boundary. Local baseline, snapshot reopen, billing, storage, registry and admin passed with temporary SQLite declarations and leak detection off under ptrace. Check hosted results for guest behavior. No APK or hardware change.

# Phase 09f · source consistency, time and IPv6 lab
PR #20 merged at 2172f54a14701b789c23a94521576ebea981bb54. PR #21 adds read consistency checks, producer start tick verification, OpenWrt guest NTP and independent IPv6 observations on Linux. Local baseline, C source validation with sanitizers, billing, storage and admin passed with the existing temporary SQLite header and ptrace limits. Verify hosted evidence at HEAD. No device or APK changes.

# Phase 09e · lease monitoring lab
PR #19 merged at 43ee4e218e01a3edb0ce4268ccfcf8b2cc9e9acf. PR #20 adds an isolated procd-supervised DHCPv4 consumer and separate synthetic IPv6 ownership checks. Local GCC sanitizers, baseline, billing, registry, storage and admin passed with temporary SQLite declarations and leak detection disabled under ptrace. The [guest run](https://github.com/devtanvirul/Kahaf-OS/actions/runs/50719678286/job/156508781397) at 3e22ac2 passed loss, automatic restart, new producer generation and clock gating. Confirm the latest PR results at HEAD. No changes to the live router or APK.

# Phase 09d · DHCPv4 lease validation
PR #18 merged at 90225c691189a832e3c4496e4fc99df84259a50e. Branch phase-9/dhcp-bindings adds a C snapshot validator and a guest DHCPv4 lab. Local sanitizer and baseline, records, billing, storage and admin checks passed using the existing local SQLite declarations and ptrace limits. The [initial guest run](https://github.com/devtanvirul/Kahaf-OS/actions/runs/50671576742) passed conflict and reconnect tests. Verify both compiler jobs and openwrt-policy on HEAD including short_lease and timed_out. No APK or router changes.

# Phase 09c · shared bridge lab
PR #17 merged at 7c1c2161380708f2454c407eae597d6ac148cd03. PR #18 on phase-9/shared-bridge exercises three customers over one virtual OpenWrt interface. The guest uses synthetic assignments and billing decisions. The [initial TCP run](https://github.com/devtanvirul/Kahaf-OS/actions/runs/50670704505) passed. Check hosted openwrt-policy at HEAD for both boots and the added UDP reuse assertion. No APK, real DHCP, radio, AP or live network changes.

# Phase 09b · OpenWrt forwarding lab
PR #16 merged at d110364a177571fa40a2ff41cca01f5dd0152c68. PR #17 on phase-9/openwrt-forwarding uses a disposable OpenWrt ramdisk and synthetic database decisions. The [first run](https://github.com/devtanvirul/Kahaf-OS/actions/runs/50670004300/job/156351664760) passed both reloads and TCP revocation. Require openwrt-policy at HEAD for the additional restart and drop counter assertions. No device, firmware or APK changes.

# Phase 09a · customer forwarding lab
PR #15 merged at f19edabcc01ac9d71f84c54fadc0aa3609e67e11. Branch phase-9/customer-policy exercises C and SQLite decisions on disposable Linux links. Local baseline and records passed. Network namespaces are unavailable in the editing sandbox. Verify customer-policy in Actions at HEAD. No OpenWrt package or live network changes.

# 08a.6 · private browser enrollment and password recovery
PR #14 merged at d54f119368755e41c16179536a7ecc4bbd2691b5. [PR #15](https://github.com/devtanvirul/Kahaf-OS/pull/15) on phase-5/browser-enrollment adds 0.6.0-r1 with an explicit one-use listener, Bengali browser steps and recovery under the private state lock. See [enrollment](openwrt/ENROLLMENT.md). Normal login cannot activate this feature. No changes to v7.3, database schema, WAN, LAN4 or firmware.

[First clean guest run](https://github.com/devtanvirul/Kahaf-OS/actions/runs/50655391284/job/156306044898) at a90d320cc399ecef3d5ff46109d9dcb629d3c71c passed fresh setup, upgrade recovery, certificate rejection, Chrome login and both removal checks. [Filogic](https://github.com/devtanvirul/Kahaf-OS/actions/runs/50655391284/job/156306045150) passed the independent staged suite. Final checks also cover split TLS requests, concurrent claims and guarded recovery failures.

Local baseline and checksums, GCC billing and parity, admin, storage, registry, enrollment races and interrupted loopback TLS checks passed. Local tests used the matching temporary SQLite 3.46.1 header template and system library, a loopback test binding and leak detection disabled under ptrace. Hosted CI uses real isolated links and normal sanitizer settings. Require both SDK jobs plus all six regression jobs at HEAD. Exact run links, build sizes and hashes belong in PR #15. Real-device trust onboarding and hardware work remain gated.

# 08a.5 · clean installation and private provisioning
PR #13 merged at dd70ee855da325a8d6bd115fd8f4336ac19130f8. [PR #14](https://github.com/devtanvirul/Kahaf-OS/pull/14) on phase-5/clean-install adds 0.5.0-r1, offline TLS identity creation and rotation, and a [separate installation lab](openwrt/INSTALL.md). The target SDK remains mediatek/filogic. Package transactions use the SDK matching the clean armsr/armv8 guest. Keep these results separate. No v7.3 changes, customer data, live network edits, router access or firmware work.

[Initial clean guest evidence](https://github.com/devtanvirul/Kahaf-OS/actions/runs/50652541722/job/156297123390) at 389d8aef2045ddbe5b50df1fd6bd823a070539c7 showed fresh and upgrade passes, rejection of an untrusted feed, signed local dependency resolution and authenticated Chrome reads. [Filogic](https://github.com/devtanvirul/Kahaf-OS/actions/runs/50652541722/job/156297123635) passed the separate staged recovery checks. Final lab changes exercise the pre-deinstall hooks directly, verify process exit and strengthen identity tests.

Local baseline, all 36 reference hashes, package staging, shell checks, init contract and focused identity checks passed. Local identity tests used a temporary harness with the native directory lock and ASan/UBSan, leak checks disabled under ptrace. Full worker tests run on GitHub with SQLite headers and leak checks. See the PR for exact final SHA, run links and target package size. No approval for merge or deployment.

# 08a.4 · private HTTPS in OpenWrt
PR #12 merged at 037bf6b683c6e974a040d8234a56914c3aef450a. PR [#13](https://github.com/devtanvirul/Kahaf-OS/pull/13) on phase-5/native-tls adds the 0.4.0-r1 APK, separate HTTPS procd process, management-only binding and browser-to-service lab. The package is disabled by default. See [HTTPS](openwrt/HTTPS.md) for trust assumptions and evidence. The v7.3 emulator and v2 database format are unchanged.

[First guest pass](https://github.com/devtanvirul/Kahaf-OS/actions/runs/50646687814) at 2be9279fe3e71b03db796c8f303d111d8b9651bd verified Chrome → OpenWrt TLS → private service, denied customer TCP with routed ICMP, worker 989 → 1151 under procd 852, stale-session rejection, logout, stop and unchanged DB. [Linux isolation tests](https://github.com/devtanvirul/Kahaf-OS/actions/runs/50647013911) at a99857dbb716b63909f577e1c00b672fe74669ba also verified native TLS with IP SAN and rapid restart on IPv4 and IPv6. See PR #13 for final HEAD evidence.

Local baseline, staging, strict C builds, init contracts and loopback protocol checks passed. The local sandbox denies Unix sockets and lacks SQLite headers. Local billing passed with leak detection disabled under ptrace. Hosted checks use normal headers and leak detection. Verify both workflow runs at PR HEAD after documentation updates. No installed-device, real LAN, reboot, power-loss or firmware claim.

# Native panel adapter · PR #11 merged at e3c6e5e43eeaf7d0c63d9e41be454f802698aba8
Branch phase-5/native-panel adds a C CGI and private assets in the 0.3.0 package. See native/panel/README.md. Local baseline, staging, syntax and C compilation passed. Verify both Chrome CGI and ARM64 guest markers on the latest SHA before accepting. No target web listener or hardware rollout.

# PR #11 · service supervision and panel
PR #10 merged at f26a05fcc066db8712c81fa116719b679eacac75. Branch phase-5/procd-panel adds two independent checks. See openwrt/SERVICE.md for the ARM64 guest and host/README.md for the loopback panel. Require both filogic and https logs on HEAD. Local baseline, billing, storage, admin and init contract passed with the earlier SQLite and ptrace limitations. Hosted runners cover Chrome and named Unix sockets. No live router, management LAN listener or power-loss test.

## OpenWrt procd service lab
PR #9 merged at ce697e8. Branch phase-5/procd-service adds a disabled-by-default UCI gate, foreground service, Unix socket and lifecycle tests. Local init contract passed. This sandbox restricts creation of named Unix sockets, so verify service execution, extracted APK and QEMU results on the latest hosted SHA. No real procd, router, network or physical reboot test. See openwrt/SERVICE.md.

# Phase 5C.2 — host setup and interface binding
PR #7 merged at 387d1fd. Branch phase-5/private-setup. Local GCC release and ASan/UBSan, Node, native and HTTPS API tests passed with the earlier host SQLite and ptrace limitations. This environment lacks Chromium and denies netlink creation. Verify hosted Chrome, virtual network, ARM64 Linux and GCC/Clang checks on the exact SHA. No board, firmware or OpenWrt package test. See native/SETUP.md.

## Phase 5C — first native read worker
PR #6 merged at d064d3c. Branch phase-5/native-admin. Local Node, GCC, native IPC, recovery and HTTPS API tests passed. Local release and sanitizer tests used the same SQLite header workaround and ptrace limits as Phase 4. Local Chromium binary is absent. Verify Chrome, Clang, leak detection and ARM64 Linux jobs on the latest hosted SHA. No SDK, hardware, actual AP, LAN or portal isolation evidence. The Python HTTPS supervisor remains a host reference.

## Phase 5B — read-only host HTTPS
PR #4 merged at e4bbae1 and PR #5 at db604af. Phase 5B branch phase-5/https-reads. Local Node, GCC and HTTPS API checks passed including rotation and unchanged database. The local Chromium wrapper lacks its browser binary. Check the separate GitHub Chrome jobs on the latest commit for actual browser evidence. No live router, LAN or portal testing. Python is host-only.

## Phase 5A — authenticated reads
Branch phase-5/admin-reads builds on PR #4 (hosted run 50635907424 passed). Host auth and private customer/device read tests passed locally under GCC release and ASan/UBSan. Verify the latest Actions SHA. No HTTP adapter, credential storage, UI login or hardware benchmarks yet.

## Phase 4 — host customer and device registry
PR #3 merged at 3912a94. Task 06 host scope on phase-4/customers. Local Node baseline, GCC release and ASan/UBSan passed registry, storage, billing and 12,960 reference comparisons per build. Local SQLite 3.46.1 used temporary external API declarations because development headers were absent. Local leak checks disabled under ptrace. Verify hosted GCC/Clang with distribution headers, leak checks and Chrome on the latest SHA.
No live network enforcement, device discovery, traffic counters, AP/last-seen telemetry, firmware, real UI wiring or authenticated HTTP yet. Hardware reboot, power loss, backup restore and flash space remain unverified.
Target observed in LuCI: Cudy WR3000S v1, mediatek/filogic, ARMv8, OpenWrt 25.12.6, kernel 6.12.112. Exact board identifier, flash layout, package ABI and recovery method still need verification. No router credentials, personal data or live configuration belong here.

## Native packaging checkpoint
Phase-5/openwrt-sdk starts from PR #8. Official SDK and profiles checks matched mediatek/filogic, Cudy WR3000S v1, revision r33311-981c978eff and aarch64_cortex-a53. The release tag commit is 64900e756efa667774214f9c6b17c113222e01f7 and separately pins this revision. Check the latest PR and Actions for build and emulation evidence. Local GCC, Node, staging, storage, admin and native tests passed with the prior host limitations. No install or device ABI verification.
