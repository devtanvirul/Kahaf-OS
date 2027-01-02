# Resume prompt for Codex or Claude Code


Read AGENTS.md and the linked project documents. Confirm the branch, git status, latest commit and test results. Compare actual files with STATUS.md. Continue the first unblocked task in TASKS.md. Protect v7.3 and preserve prior changes. Work in a separate branch. Run tests, document gaps and leave a resumable checkpoint. No production deployment or network changes.

## Current checkpoint · Package 0.71.1, the customer page inside the panel in its right colours

State on 2027-01-02. Check it against main, the open pull requests and their checks first.

| Part | State |
| --- | --- |
| Whole project in one file | [START-HERE.md](START-HERE.md), asked for by the owner on 2026-12-26 to hand the project to another AI. Keep its section 2 current. |
| Release | The owner asked on 2026-12-26 to keep the .bin of 0.54.0 for good: [v0.54.0](https://github.com/devtanvirul/kahaf-os/releases/tag/v0.54.0), made by .github/workflows/release.yml from the run below. This was a request for one release, not for automatic ones. The repository is public, so everybody can download it. |
| main | 0.57.0 (#180, 33cea7c), 0.56.1 (#179, 51b9da7) and 0.56.0 (#177), all merged on 2026-12-27, 0.55.1 with #176 on the same day. 0.55.0 came with #174 on 2026-12-26. 0.54.0 came with #171 on 2026-12-25. 0.53.0 came with #169. 0.51.0 and 0.52.0 came with #167 on the same day. |
| Commit numbers | The owner had main rewritten on 2026-12-29, so that only the owner is named as author. Files, dates and order are the same, the numbers of all commits changed. Numbers written here before that day are found through the release tags or the pull requests, not in main. |
| 0.71.1 | Reported by the owner on 2027-01-02 with pictures of the panel. PREVIEW-LOOKS in BUGS.md: host/lux.css, host/preview.js, `twin` in tests/billing_flow.py. |
| 0.71.0 | Asked for by the owner on 2027-01-02 with release, after an emulator of it. Look: host/lux.css over the older styles in a layer, host/art.js, policy/portal_page.c and policy/beam.h. Pictures and fonts: host/look, list in native/look.h, given out by native/panel/https.c and portal/portal.c (`picture`). tests/scene.py in place of tests/landscape.py. docs/PREMIUM.md. App 1.4.0 stays, chosen by the owner. Merged with #214 (b41df65), all checks passed on the branch. Released on 2027-01-02 as [v0.71.0](https://github.com/devtanvirul/kahaf-os/releases/tag/v0.71.0) with app 1.4.0 and the guide: image run 53329586858, .bin 13,803,796 bytes, SHA-256 f727dbd157520842d2a412867ca1ebf631b8e0ca6fc5687fb74b5cc4e0748763. Not known to be on the router. |
| 0.70.0 | Asked for by the owner on 2027-01-01 with release. Form: host/collect.js. Rules: `billing_postpone` with skip, `billing_settled` in backend/billing.c, `store_postpone` in backend/storage.c, operation 86 answers one byte more (day of renewal). Part of a month as days: `paidUpTo` in host/later.js, `months` in policy/portal_page.c. docs/PAY-NEXT-MONTH.md. Also PORTAL-SIGN (enforce/gate.c) and the OpenWrt build tools in the cache of main (sdk.yml). Merged with #212 (c2891e3), all checks passed on the branch. Released as [v0.70.0](https://github.com/devtanvirul/kahaf-os/releases/tag/v0.70.0) with app 1.4.0 and the guide: image run 53138410949, .bin 13,199,636 bytes, SHA-256 1e288dfb39f1e9a1a3768746094ef972fec0db2063f929fe089b8f8eb1eccf6c. Not known to be on the router. |
| 0.69.1 | The owner's router runs 0.69.0 since 2027-01-01, said by the owner. LUCI-OLD-PAGE: openwrt/kahaf-admin/files/kahaf-luci.defaults. Setup guide with pictures: docs/SETUP-BN.md and .pdf, attached by release.yml. Merged with #210 (111602a), all checks passed on the branch and on main. Released as [v0.69.1](https://github.com/devtanvirul/kahaf-os/releases/tag/v0.69.1) with app 1.4.0: image run 53119079574, .bin 13,189,396 bytes, SHA-256 9bf876c64cefa4072a6cfc32cf732353e72e4568cae4a922ce8b246dbff1f052. Not known to be on the router. |
| 0.69.0 | Asked for by the owner on 2027-01-01 with release. New root program drive/ (main.c calls and service, pack.c collecting, sealing and restore, post.c the sender without rights), LuCI files drive.js and script.js (the owner's Google Apps Script), operation 111 in policy/drive_state.h. tests/drive.sh runs the real script in an imitated Google. docs/DRIVE.md. Merged with #208 (cbe4367), all checks passed on the branch. Released as [v0.69.0](https://github.com/devtanvirul/kahaf-os/releases/tag/v0.69.0) with app 1.4.0: image run 53104984089, .bin 13,189,396 bytes, SHA-256 70d2122d3702d16d2ee9bfb03b6b42bb9437927d5e9cd8a5ff53ba01328806ea. Real Google and real router untested. |
| 0.68.0 | Asked for by the owner on 2027-01-01 with merge and public release. Order of the Overview and the box for a fault (faultStrip): host/order.js, host/order.css. Top customers and Router traffic are two parts now: host/today.js. Data of today in the list: host/cards.js, from cardsUsed. No program on the router changed. docs/ORDER.md. Merged with #206 (4cf1d98), all checks passed on the branch and on main. Released as [v0.68.0](https://github.com/devtanvirul/kahaf-os/releases/tag/v0.68.0) with app 1.4.0: image run 53069354300, .bin 13,168,916 bytes, SHA-256 641a9bc8ffc02a0c1f9e52ae13efe231b10d67b09e9d685fbef1b804e95f2359. Not known to be on the router. |
| 0.67.0 | Asked for by the owner on 2026-12-31 with a brief of 17 points and a public release once everything passes. Order of the pages: host/order.js and host/order.css, the last files of the bundle, they move parts that the earlier files made. Charts: host/charts.js. Many requests on one connection: native/panel/https.c. Bundled reads: native/panel/bundle.h. Data of each device: operation 110 in policy/device_totals.c. Folded bill: policy/portal_page.c. docs/ORDER.md. Merged with #203 (22de2b6) and #204 (7bbae49, only a test), all checks passed on the branch and on main. Released on 2027-01-01 as [v0.67.0](https://github.com/devtanvirul/kahaf-os/releases/tag/v0.67.0) with app 1.4.0: image run 53057864935, .bin 13,168,916 bytes, SHA-256 96b7e74ede08519e19a8f1c4b305ab8ff680a61227d09cacebc393637cf18ab7. No report of it on a real router yet. |
| 0.66.0 | Asked for by the owner on 2026-12-31 with merge and public release once everything passes (#200, in place of #199). Firmware from the panel: control/firmware.c, operation 105, native/panel/firmware.h, host/flash.js. Billing: host/tariff.js, dues.js, batch.js, journal.js, summary.js, book.js, folio.js. Notes, corrected receipts, names, conflicts and the book of entries: policy/extra.c, operations 106 to 109. Daily copy: policy/backups.c. Transaction IDs: policy/claims.c, file version 2, which reads version 1. docs/MONTHLY.md. Merged with #200 (b47e0e7), all checks passed on the branch and on main. Released on 2026-12-31 as [v0.66.0](https://github.com/devtanvirul/kahaf-os/releases/tag/v0.66.0) with app 1.4.0: image run 52944674724, .bin 13,148,436 bytes, SHA-256 05a218e885dc01a268461e14a74171ea95aeb851a45171f3835c59d07a0dba5d. Not on a real router yet. |
| 0.65.0 | Asked for by the owner on 2026-12-29 with a push to GitHub once everything passes, then a public release. Tabs Customers, Home and Guest on the Devices page: operation 97 in policy/nearby.c, /api/nearby-other, host/nearby.js. See STATUS. Merged with #196 (61d47a3), all checks passed on the branch and on main. Released on 2026-12-30 as [v0.65.0](https://github.com/devtanvirul/kahaf-os/releases/tag/v0.65.0) with app 1.4.0: image run 52581555713, .bin 13,107,476 bytes, SHA-256 7d80deb69902cb47e1b62776166ad3c7e2616336ecbe061905254d7aac0f46d3. No report of it on a real router yet. |
| 0.64.0 | Asked for by the owner on 2026-12-29 with merge, image and public release once everything passes. Words of the customer pages in policy/words.h (add new ones at the end only), sample customers in policy/samples.c, operations 94 to 96 in policy/wording.c, page host/words.js, previews in host/preview.js drawn from the router's own page. Ring in place of the boat in policy/portal_page.c and host/art.js. Boxes for the counts in host/style.css and host/reports.css. The isolated payment lab has no operations 94 to 96, its browser test gets the pages from preview/pages.c. docs/PORTAL-WORDS.md. Merged with #194 (e207e71), all checks passed on the branch and on main (run 52503801040). Released the same day as [v0.64.0](https://github.com/devtanvirul/kahaf-os/releases/tag/v0.64.0) with app 1.4.0: image run 52503808266, .bin 13,107,476 bytes, SHA-256 d286ab07ebf74568ddb28df0ad4a6c7ee55d9a07ed18790c682ef1d2314adabe. No report of it on a real router yet. |
| 0.63.0 | The river, approved by the owner on 2026-12-29 from a sample, with merge, image and public release once everything passes, in place of 0.62.0. Live river and boat in host/live.js, picture in host/art.js, line and sheet of a customer in host/cards.js, tickets in policy/portal_page.c and host/phone.js, app 1.4.0. A test that needs the actions of a customer opens the sheet first (unfold and fold in tests/billing_flow.py). docs/RIVER.md. Merged with #192 (696f96a), all checks passed on the branch and on main (run 52485542667). Released the same day as [v0.63.0](https://github.com/devtanvirul/kahaf-os/releases/tag/v0.63.0) with app 1.4.0: image run 52485568049, .bin 13,086,996 bytes like 0.61.0, SHA-256 42da7a3eb026e872d6a9820fb1112ab2cf66649eeb9dca01f9374ddef65281ba. No report of it on a real router yet. |
| 0.62.0 | Merged with #191 (3d68c69), never published: the owner stopped the release for 0.63.0. The look that the owner supplied as a patch on 2026-12-29: colours in host/style.css and host/reports.css, picture and clock in host/art.js, customer pages in policy/portal_page.c, its picture policy/landscape.h from `python3 tests/landscape.py --write`. openwrt/pack shortens the scripts when the image is built, openwrt/sdk.sh installs it. Samples for a browser in preview/. The owner asked on 2026-12-29 for merge, image and public release once everything passes, with app 1.3.0 in the same colours. docs/WATERFRONT.md. |
| 0.61.0 | Merged with #188 (dccf0c8). Public with the APK of app 1.2.0 as [v0.61.0](https://github.com/devtanvirul/kahaf-os/releases/tag/v0.61.0), image run 52392982974, 13,086,996 bytes, SHA-256 e3589ec9…ffaa. Not known to be on the router. The Telegram bot: bot/ (main loop, telegram.c for HTTPS, screens.c for every page), policy/bot_link.c (token, code, account, what its session may do), operations 88 to 93, host/telegram.js, kahaf-bot.init, docs/TELEGRAM.md. The package holds the pages of the panel only as .gz, without comments (openwrt/stage.sh). Approved by the owner on 2026-12-29 with one image and one public release together with 0.60.0. |
| 0.60.0 | "Pay next month": whole unpaid months, a last day that the owner chooses, docs/PAY-NEXT-MONTH.md. Kept in the grace value of the plan (backend/billing.c), operations 86 and 87, host/later.js, months on the customer page. App 1.2.0 with light, dark and system (mobile/core/src/settings.rs, Screen.java). Approved by the owner on 2026-12-29 with a push to GitHub. Merged with #187, released together with 0.61.0. |
| 0.59.0 | Merged with #186 (2b1044e). Public with the APK of app 1.1.0 as [v0.59.0](https://github.com/devtanvirul/kahaf-os/releases/tag/v0.59.0), image run 52301516773, SHA-256 3ff789f9…2a48. Not known to be on the router. Bangla QR on the customer page, requests that the owner confirms, and names that stay open after expiry: docs/PAYMENT-QR.md. Operations 82 to 85 (policy/told.c), files payqr and payclaims beside billing.db, enforce/open.c, host/scan.js, host/payqr.js, host/claims.js, app 1.1.0. Approved by the owner on 2026-12-28 with one public release. The owner adds the real QR in the panel. |
| 0.58.0 | Merged with #182. The Android app in mobile/ and its counts on the router: operations 80 and 81 (policy/watch.c), /api/watch and /api/alerts (native/panel/watch.h), host/pocket.js. The signing key of the app is with the owner, not in the repository: an update needs the same key. The signed APK is in release/ and went into the public release with the .bin, as the owner asked on 2026-12-28: [v0.58.0](https://github.com/devtanvirul/kahaf-os/releases/tag/v0.58.0), image run 52258712731, SHA-256 c1c70051…2ed4. The owner wrote on 2026-12-28 that everything works, without naming the version. |
| 0.57.1 | Each new connection to port 80 clears the map origin for its source port (enforce/gate.c), see PORTAL-FEED in BUGS. The owner asked for this repair before the public release. That release is the first one after 0.55.0 and holds 0.55.1 to 0.57.1. |
| 0.57.0 | Merged with #180. The bill of the grace period: basis DAILY in backend/billing.c, stored as AUTO, the day of a cut in read_entry (backend/storage.c), "daily" in the requests 8 and 9, extra and bill in the Notice of policy/portal.c, billToday and overdueOf in host/payments.js. The owner chose that the shown amount buys a month from today, and asked for one image and one release together with 0.56.1. |
| 0.56.1 | Merged with #179. The guest code in "Plan and access" (host/payments.js, host/voucher.js), see GUEST-PLAN in BUGS. The owner asked on 2026-12-27 for its image and a public release, now together with 0.57.1. |
| 0.56.0 | On the router by the owner's word of 2026-12-27. Guest codes (policy/guest_code.c, portal/attempts.c, /guest and /welcome in portal/portal.c, requests 78 and 79, host/voucher.js) and the last day of grace as a date (host/payments.js). Merged on 2026-12-27 with #177 (1c6e848). Image run 52086283246 of that commit, SHA-256 `1c6abbb7676a132bc02cd9282956664b2a25ddb5f07f196ff79188dc8dabc064`, holds 0.55.1 too. No GitHub release: the owner has not asked for one. |
| 0.55.1 | Merged on 2026-12-27 with #176 (73b0ee5). The line from the default route (status_wan) and the sockets (read_ports) in native/status.c, both part of the answer to request 43, shown by host/health.js. See WAN-UNSET in BUGS. |
| 0.55.0 | Merged on 2026-12-26 with #174 after the owner agreed. Image: run 51998926499 of f7713ca, 13,148,436 bytes, SHA-256 `6cf56b094057508914d59f776dbfbb3d2820e955f024d0d8e3487cd8032770c4`, given to the owner. Kept as the release [v0.55.0](https://github.com/devtanvirul/kahaf-os/releases/tag/v0.55.0), asked for by the owner on 2026-12-27. On 2026-12-27 the owner wrote the image of 0.55.0 to the router and reported that everything is fine, without details. Open: a live speed against a speed test and the memory after a day. Look: host/style.css, host/reports.css, host/art.js (landscape and router), host/shell.js. Speeds: traffic/peek.c and traffic/live.c read the counters while policy/live_state.c says that somebody watches, policy/live.c answers 76 (speeds) and 77 (settings), host/live.js and host/monitor.js show them. New pages in host/tools.js, search in host/quick.js, cards in host/cards.js. Customer pages: policy/portal_page.c, its picture policy/landscape.h comes from `python3 tests/landscape.py --write`. Tests: tests/live_panel.sh, tests/upgrade.sh. For screenshots `bash tests/live_panel.sh serve DIR` keeps a whole router with 62 made-up customers running. See docs/RIDGE.md. |
| 0.54.0 | The list of given addresses goes to flash and comes back before dnsmasq starts (ports/addresses.c, kahaf-addresses.init), see ADDRESS-TWICE in BUGS. Came out of a review for the TL-MR3420 of the owner, see OLD-ROUTER-STALLS. |
| 0.53.0 | This router answers new devices at once (`noping`, kahaf-ports.init), so that access points do not turn on their own address server, see AP-SMART-DHCP in BUGS. "Stay signed in on this device" (operations 74 and 75, admin_stay and admin_resume in backend/admin.c, native/panel/stay.h, host/device.js), see openwrt/HTTPS.md. PR #169. |
| 0.52.0 | New look of all customer pages with smaller text (policy/portal_page.c, one shared style in open_page, portal_render_note for the pages without a customer), the same look in the previews of the panel (host/reports.css), link to devtanvirul.com on every page, in the panel and in LuCI. |
| 0.51.0 | The saved customer name on each registered device of the Devices page, and the search by it (operation 73, names_request in policy/find.c), see DEVICE-NAME in BUGS. PR #167. |
| 0.50.0 | Other routers cannot hand out addresses on the customer network, warning on Overview and Devices (ports/, policy/foreign.c, host/foreign.js, kahaf-ports.init), see openwrt/SERVICE.md and FOREIGN-DHCP in BUGS. PR #165. |
| 0.49.0 | The reminder of the grace period on every phone behind a customer's router (portal/crowd.c, enforce/gate.c), see docs/REMINDER.md and REMINDER-ROUTER in BUGS. PR #163. |
| 0.48.0 | Customer routers through ZeroTier: switch on the Network page (control/reach.c, host/reach.js), link on the Devices page. PR #161. |
| 0.47.1 | New customer networks let the owner open the pages of customer routers, see CUSTOMER-ROUTER-PAGE in BUGS. PR #159. The owner's router has the two settings already, made by hand on 2026-12-25. |
| 0.47.0 | Notice page behind old routers, country and channel for 5 GHz in Bangladesh, personal Wi-Fi in the panel, see CHANGELOG and PORTAL-DNS, PORTAL-LEASE, BD-5GHZ in BUGS. PR #158. |
| 0.46.0 | The owner's own certificate authority, line 7 of the LuCI page, off until pressed, see openwrt/HTTPS.md. The owner chose it on 2026-12-24. PR #157. |
| 0.45.0 | Payment reminder in the grace period through the connection check of the phone, editable texts with {days}, {left} and {due}, see docs/REMINDER.md. Fourth of the four features. PR #156. |
| 0.44.0 | Certificates of the panel renew by themselves 45 days before their end and last 820 days. Third of the four features. The local authority followed in 0.46.0. PR #155. |
| 0.43.0 | LuCI through the owner's ZeroTier network, a switch of its own, off by default, see docs/REMOTE-ACCESS.md. Second of the four features. PR #154. |
| 0.42.0 | The MAC address of the asking device on the page for unregistered devices and blocked customers. First of the four features ordered on 2026-12-24, the list is in TASKS. PR #153. |
| 0.41.0 | Page for a device that is not registered, with a red icon, the support phone and texts edited under Billing portal, see CHANGELOG. PR #152. Not on the router yet. |
| 0.40.0 | Second check asked for by the owner: full storage, fewer requests, tidier pages, see CHANGELOG. |
| 0.39.0 | Every backup can be deleted, new Database page, sign-in page like v7.3, and the firmware image job. Merged, not on the router yet. |
| Image to use | Run [51835008179](https://github.com/devtanvirul/Kahaf-OS/actions/runs/51835008179) on main, 0.54.0, kept until 2026-12-28 19:21 UTC. SHA-256 of the .bin 92d4828323e2d2995e8947d18b5fc9e981dbc1d8dc902382ccf7391977b7261b. Given to the owner with the install steps on 2026-12-25 UTC, not on the router yet. It replaces 0.53.0 (run 51805645577) and all older images. |
| Image | .github/workflows/image.yml builds it from OpenWrt's own image builder, compares it with the official file and starts it twice in QEMU. The owner allowed the working thread to start the build with the file on main. [IMAGE.md](docs/IMAGE.md) has the limits, the preparation and the way back. Nothing is written to the router yet. |
| 0.38.2 | The panel opens over a slow link, first device in "Add customer", readable list in "Approve". Not on the router yet. |
| 0.38.1 | On the router since 2026-12-23. The router joined the owner's ZeroTier network and line 5 says "Running at". From the phone on mobile data the sign-in page opens, signing in failed, see SLOW-LINK in BUGS. |
| 0.38.0 | Panel from outside through ZeroTier. On the router since 2026-12-23, signed build [51368972058](https://github.com/devtanvirul/Kahaf-OS/actions/runs/51368972058). The package zerotier is installed, the network is saved, the router has not joined it. The owner chose the paid ZeroTier plan. |
| 0.37.0 | A reload keeps the sign-in, longer sessions, passwords from 6 characters. Asked for by the owner. On the router with 0.38.0. The owner confirms that a reload keeps the sign-in. |
| Reviewed | The joined change of 0.35.0 was read as a whole twice. No blocking fault. The rule for VLAN ID 0 is changed: the usual rules apply to such frames instead of dropping all of them, see VLAN-ZERO in BUGS. |
| Checked locally | 0.36.0 and 0.36.1: tests/check.sh and tests/billing_panel.sh. 0.35.0: tests/check.sh, tests/init.sh, policy_service, traffic_service and portal_service in full. fq_codel, flow tables and IPv6 are not in that kernel, the hosted jobs have them. |

### On the owner's router
There is one router and it is in use. [The results](docs/PHASE11.md#results-on-the-owners-router): installation, customer Wi-Fi, panel, billing, reversal, deletion and restore work by the owner's report. The owner installed 0.36.1 on 2026-12-23. "Flow offloading type" is None. The owner agreed that the internet may go down that evening for the tests. That is no yes for a reset, flashing, LAN4 or flow offloading. D1 gave 0.25 GB for about 0.28 GB of downloads. D2 passed by the owner's report: blocking and an expired plan stop the internet of the test phone, the notice page opens, and unblocking brings the internet back. Only one phone was tried. D3 works by the owner's report, without numbers. D4 runs since 21:06 Dhaka time with 125.33 MiB of memory available and 3.79 MiB of disk used, after half an hour of load on two phones 125.16 and 3.91. Not finished: one day with everything (D4), real customers (E). Follow [BENCH.md](docs/BENCH.md) and ask for a yes before every stage. A yes for one stage is none for the next.

### Next steps
0. The owner reset the router on 2026-12-24 and set it up anew with 0.40.0. Which version runs now has to be read in System → Software. The panel's warning about other address servers was seen there on 2026-12-25, so it is 0.50.0 or newer. Before that the owner pings 10.66.0.88 while the TL-MR3420 is off, see OLD-ROUTER-STALLS in BUGS. Then 0.54.0, which the owner writes themselves, and afterwards every access point and customer router is switched off and on once: fresh "Generate archive", "Keep settings" ticked, no reset afterwards. Then the Devices page shows the saved customer names, the customer pages look right on a phone, a phone gets 10.66.0.x on both bands, the panel names the D-Link while its DHCP server is on, and phones behind the TP-Link Archer C64 on LAN 1 (access point mode, its WAN socket) stay connected for a day, while the time in the warning of the panel does not renew (AP-SMART-DHCP in BUGS). "Stay signed in on this device" is ticked once at home and once on the ZeroTier address. Then the list for real phones in docs/REMINDER.md, and the file of line 7 on the owner's own devices.
1. Check that main is green. ipv6-evidence can run out of its five minutes when the Ubuntu mirror is slow, then run it again once.
2. Done on 2026-12-23: signed build 51343217743 (0.36.1) is installed. For a later build the owner starts "Signed package for the hardware test" personally, restores the key archive of that very build (the router restarts), updates the lists, uploads the .apk and restarts the router once if programs changed.
3. Remove the hand-written chown line from System → Startup → Local Startup, after a yes.
4. End of D4: reading of memory and disk about 21:00 Dhaka time on 2026-12-24. Pass: 60 MB of memory and 5 MB of disk free. Then one or two real customers.
5. Confirm on the phone that signing in through ZeroTier works with 0.38.2 or later, and that LuCI does not open on the ZeroTier address.
6. Work without the router: the open rows of BUGS.md (LUCI-REREAD, HTTPS-HANGS). Earlier devices in the MAC form need a decision first, see TASKS.

### Working lessons
- Owner: write in Bengali, short, one click at a time with the exact button names. Admin panel in English, customer page in Bengali. The owner works in a browser only. When something fails on the router, repair and test it here first. Do not ask for more trial steps there, and never suggest deleting records.
- Standing permission by the owner: branches, commits, pull requests, CI repairs, and merging when all checks passed on the last commit. On 2026-12-23 the owner also asked for the firmware image to be built. Not covered: anything on the router or its network, and writing an image to it. That needs its own yes.
- Every signed build has its own key. Without its archive LuCI says "UNTRUSTED signature". A router reset removes the key.
- An OpenWrt backup holds files but no folders, and rpcd works with umask 0077. Test with that.
- The panel uses a self-signed certificate. The owner passes the browser's warning and signs in personally.
- The guest has no radio, no netifd and only the device files that openwrt/lab/install-init makes, so Wi-Fi and network reloads are never proven there. SDK and guest tests run only in GitHub Actions.
- tests/billing_panel.sh runs as root and takes about 12 minutes, also side by side with other tests. native, storage, admin and https refuse root. tests/policy_service.sh can miss its speed limit by a hair on a slow machine.
- A version number stands in openwrt/kahaf-admin/Makefile, openwrt/INSTALL.md, openwrt/lab/install.sh and openwrt/lab/install-init. Worker operations 48 to 75 and helper actions 1 to 34 are taken.
- The root file system of OpenWrt 25.12.6 for x86 is on Docker Hub, openwrt/rootfs:x86_64-v25.12.6. In a chroot with /dev/random, ubusd and rpcd its uhttpd and LuCI answer a browser. That finds faults of the web server in seconds instead of a run of clean-install.
- No file with ubootmod in its name: Cudy's recovery cannot bring back a changed bootloader. LuCI names the model "Cudy WR3000S v1", which is the stock layout and not ubootmod.

### Code notes
The System page (main.control) uses control/main.c, a root helper that can change a few named options and nothing else (setting.c saves one). A new switch needs its own entry in control/control.h, control/main.c, policy/switches.c and host/system.js. Network settings need the way back in control/guard.c: keep the old file on flash, apply, and restore it unless the owner confirms. wifi.c, radio.c and dhcp.c touch only sections whose interface sits on main.customer, uplink.c only the interface named in main.uplink. guest.c writes only sections named kahaf_guest*, in four files as one change: pass guard.c the files as a sum of GUARD_ values. Never compare section names after a change: libuci derives anonymous names from the options.

First setup, password reset and certificate renewal are in setup/main.c, an rpcd exec plugin, with the LuCI page in openwrt/kahaf-admin/files/luci/. Its methods take no argument. Keep it so: values belong in UCI, where LuCI already checks the session. luci/customer.js creates the customer network with LuCI's own uci and apply with rollback. It only adds sections named kahaf_customer* and never switches a radio on.

Read the [delivery matrix](docs/REQUIREMENTS.md#delivery-matrix) before choosing work. Prefer rows where a lab component has no packaged equivalent. Package 0.8.0 contains the billing writer (main.billing), overview, traffic collector (main.traffic, source in traffic/), customer portal (main.portal, source in portal/), rotating backups and off-router copies (policy/backups.c, policy/archive.c). Code that replaces billing.db must hold store_guard(). A new operation that saves a dated record must be listed in dated() in policy/payment_worker.c. Use policy/clock_rule.h for any clock check. Access enforcement (main.policy, source in enforce/) and record deletion (policy/records.c) follow in 0.9.0. Speed limits are token buckets in the same table. Next: network profile and system screens. Keep each behind its own default-off gate. The physical gates in Task 04 are unchanged.


## History · Keyboard directory tests and Task 04 hold

Check main, open PRs and the HTTPS job for both keyboard search markers. The owner has one active router. Use existing owner-provided, redacted evidence only. See docs/TARGET-EVIDENCE.md. Model and Ver alone cannot determine the installed layout. No live changes, firmware build or hardware verification. Keep English administration and Bengali customer delivery.

## History · Phase 11 lab results and target gates

Read [Phase 11 evidence](docs/PHASE11.md), firmware/README.md and the top of STATUS.md. Compare main, open PRs and CI first. Keep English administration and Bengali customer delivery. No production mode control is enabled. Keep the frozen emulator, LAN4 and all live networks unchanged. The next target checks depend on independent identification, recovery evidence and owner permission. Do not infer the boot layout from the product name or from the stock image comparison. Phase 12 remains gated.

## History · Dedicated procd mode panel
Check main, PRs #102–105 and current CI, including guest-durability and SDK jobs. The dedicated management address 10.23.1.3 is a disposable guest fixture only. Require both new panel markers and ten fresh responses. Preserve English management, Bengali customer portal and frozen v7.3. Keep the report guest forwarding guard closed. Combine the panel with the separate real namespace queue and portal test next. Review firmware/README.md before any hardware work. Verify backup restoration, upgrade, reset and recovery on hardware only after explicit authorization and target confirmation.

## History · Live expiry
Check main, phase-11/live-lease-expiry and open PRs. Require timed expiry with an unchanged source PID and start time, retained revision, management continuity and fresh recovery. Next connect isolated packet controls and the authenticated English panel. See policy/MODES.md and docs/TESTING.md. Preserve hardware gates.
## History · Reacquisition after producer loss
Check phase-11/guest-reacquisition, main and PRs. Verify both DHCP ACKs, supervised binding, source loss, renewed mode and management continuity in guest-durability. English administration and Bengali portal per host/LANGUAGE.md. Next exercise timed expiry while the source remains alive and independent real packet withdrawal in a disposable guest. Use fresh full evidence before scoped opening. Preserve queue caps, portal isolation, personal and management paths. The existing procd guest keeps IP forwarding off. No production mutations or physical target work. See policy/MODES.md and TASKS.md.

## History · DHCP source loss
Compare phase-11/lease-producer-outage, open PRs and main. Check docs/TESTING.md markers. One enrolled TAP acquires a real guest lease. The probe requires observed SLAAC and five replies, matching MAC and a stable dnsmasq lease file. Source loss must disable changes even with an unexpired lease. The guest retains an independent closed forwarding guard. Next verify renewal and expiry across a new producer generation, then integrate packet-level withdrawal, queue and portal restoration before panel mode controls. Keep admin UI English and customer portal Bengali per owner decision. Preserve the emulator and hardware gates.

## History · Observed dual-stack evidence
Check phase-11/observed-mode-bindings, main and open PRs. Verify guest-durability and the observed dnsmasq marker. Owner language decision on 2026-12-22 supersedes earlier handoffs. English admin panel, Bengali customer portal. Preserve the frozen emulator and customer data. The two-link guest tests one enrolled station with forwarding off. Next exercise producer loss, renewal and revocation under the independent hold. Integrate real scoped traffic, queue and portal controls before enabling mode changes in the panel. No hardware changes.

## History · Independent management session
Check phase-11/mode-management-continuity, main, open PRs and guest-durability. Require the management cursor marker, supervised binding rejection, mode respawn, independent report crash, and clean stop. Review policy/MODES.md and docs/TESTING.md. The private mode worker and reader remain separate. Next replace isolated fixture evidence with independently observed leases and IPv6 confirmation in the disposable guest. Exercise producer loss, expiry, fresh activation, packet denial, queue restoration and portal separation in one supervised topology before wiring authenticated Bengali management controls. Keep all live and hardware gates closed.

## History · Supervised evidence gate
Check phase-11/supervised-evidence, main and open PRs. Verify the supervised binding marker alongside procd recovery and shared bridge interruption. The guest tests a private producer with fixture records. Its ingress guard never opens. Next integrate independent observed DHCP and IPv6 records, expiry and producer outage with real scoped packet tests in an isolated guest. Preserve queue caps and direct portal isolation, independent management and authenticated stale-session denial. Only then wire the Bengali management controls. Follow policy/MODES.md, openwrt/SERVICE.md and TASKS.md. No live changes or hardware claims.

## History · Guarded shared bridge recovery
Check phase-11/guarded-bridge-restart, main and open PRs. Require the interrupted controller marker plus dual-stack rate and portal checks. The namespace uses fixed verified lab pairs. The separate procd guest keeps forwarding off. Next integrate authoritative fresh lease and IPv6 evidence with supervised activation in an isolated guest. Verify independent guard persistence, real queue and portal restoration and management continuity together before enabling authenticated Bengali controls. Keep production disabled. Read policy/MODES.md and openwrt/SERVICE.md.

## History · Isolated procd lifecycle
Verify phase-11/procd-mode, main, open PRs and guest-durability logs. Check both markers in docs/TESTING.md. The disposable procd guest uses a test driver with an independent closed ingress guard. Next require fresh dual-stack evidence before scoped reopening, real queue and portal restoration and customer denial across supervisor failure. Preserve the report reader, management path and frozen UI. Only then connect authenticated Bengali management controls. No target deployment.

## History · Private mode worker
Check phase-11/private-mode-worker, main and open PRs first. Verify both private mode socket markers per billing compiler and native ARM64. Read policy/MODES.md, docs/TESTING.md and openwrt/SERVICE.md. Next integrate mode_serve into an isolated procd lab. Test same-UID access, worker crash with the customer guard held, automatic restart, retained revision and invalidated session. Keep the driver separate from the reader. Then exercise fresh binding, queue and portal restoration before any Bengali management integration. No production mutation or target work without approval and recovery verification. Continue unfinished TASKS.md items. Preserve all v7.3 behavior.

## History · Mode recovery on ext4
Check phase-11/mode-disk-recovery, main, open PRs and CI before editing. Read policy/MODES.md and the mode disk section of docs/TESTING.md. Require both mode cut markers and the full seven-cut recovery result. The disk has no NIC. It verifies state and controller ordering only. The namespace driver separately covers real HTB and portal rollback. Next connect the private authenticated controller to a supervised isolated adapter. Rebuild grants from fresh evidence before opening customer forwarding. Verify boot, worker crash, guard retention, independent management and session invalidation before wiring Bengali panel controls. Preserve opt-in gates, v7.3 and target restrictions.

## History · Authenticated policy mode
Verify phase-11/authenticated-mode-control, main and PR runs before resuming. Read policy/MODES.md. Require both controller markers in docs/TESTING.md. The native API and namespace driver cover authenticated state, rollback and retry. Next integrate a private supervised mode adapter with real session handling and boot reconciliation in an isolated guest. Verify stale, expired and failed operations before exposing Bengali management controls. Keep production disabled, retain independent management and personal access and do not modify the frozen emulator. Hardware, recovery, reset, updates and optional remote access gates remain.

## History · Shared TCP and portal
Check phase-11/shared-tcp-portal, main and open PRs first. Verify customer-policy markers in docs/TESTING.md. Next connect authenticated, persistent mode intent to guarded transitions. Require real credentials, stale request rejection and rollback on failed apply or interruption. The shared bridge exercises queue changes and a direct IPv4 portal, not a production selector, OS captive detection or hardware. Preserve target gates.

## History · Phase 11 shared mode rates
Compare phase-11/shared-mode-rates, main and open PRs. Require the shared rate suspension marker, measured restored caps and existing turnover tests. Next verify shared-interface mode transitions during active TCP ownership changes. Exercise expiry, refreshed binding evidence and portal isolation with the existing shaping lab. This fixture suspends rates for known stations while retaining address validation. It is not the complete OpenWrt mode selector. Production authentication, persistence, safe reset and board recovery gates remain open. No hardware or live network changes.

## History · Phase 11 mode UDP
Verify phase-11/mode-udp, main and open PRs. Require the customer-policy dual-stack UDP and TCP markers. Next verify mode transitions with multiple customers sharing one interface using the existing shaping and ownership labs. Never derive identity from a shared interface. Check established return traffic, per-device limits, expiry, notice isolation and independent access before proceeding to portal integration and authenticated mode persistence. Keep all activity off physical networks.

## History · Phase 11 established mode TCP
Check phase-11/mode-tcp, latest main and open PRs. Require the customer-policy established dual-stack marker and unchanged database checks. Next verify mode transitions for established UDP and return traffic, including prevention of stale replies and fresh policy after a rejected switch. Reuse the guarded namespace. Then address shared customer links, shaping, portal and authenticated persistence separately. No live network or router access.

## History · Phase 11 policy mode lab
Compare main, phase-11/mode-lab and open PRs with CI. Check customer-policy for dual-stack switch, rollback and file preservation. The isolated nft forwarding test follows emulator/v7.3/js/16-console.js. Next test established TCP flows across mode changes, renewed and expired customer decisions while in OpenWrt mode, and management and recovery continuity. Inspect the existing shaping, portal and OpenWrt reload fixtures first. Persistent authenticated mode controls, real deployment, recovery and hardware checks remain open. Never touch physical networks or enable remote access.

## History · Phase 11 scoped restart
Check phase-11/scoped-restart, main, open PRs and latest CI. Confirm guest-durability includes scoped rollback and five cuts. The browser only previews cleanup. Offline rehearsal never promotes a live store. Next investigate the existing v7.3 Kahaf/OpenWrt mode controls and implement an isolated mode transition and rollback test preserving billing, traffic and management/recovery access. Review existing policy, boot and isolation tests first. No real router or network changes. Keep production cleanup, target recovery, firmware and physical storage gates open.

## History · Phase 11 scoped candidate
Compare main, phase-11/scoped-stage and open PRs. Check GCC, Clang, ARM64 and guest logs for one-use staging, retained receipt and unchanged usage. Next exercise a scoped candidate interrupted before publication, abandoned-work rejection, retry and rollback with independent current and retained copies. Keep scheduler state separate. No production deletion, activation, reset or hardware operation. Review docs/REQUIREMENTS.md and TASKS.md for remaining gates.

## History · Phase 11 retained traffic
Compare phase-11/retained-traffic, main and open PRs. Require both retained traffic process cuts and retained history rollback on compiler and ARM64 jobs. Next bind an offline selection and exact reviewed impact to one-use source snapshots, rejecting stale IDs, changed data, expiry and reused reviews before creating an isolated candidate. Keep browser preview read-only. No live activation or router operations.

## History · Phase 11 traffic panel
Check phase-11/traffic-panel, main, open PRs and CI. Require Bengali traffic impact in both 360px panels and stale review rejection after an external commit. Next test scoped cleanup on an isolated offline copy only, comparing every remaining account day with its devices. Protect billing, scheduler, pending rows, identity and source files. Keep mutation away from browser and production pending independent recovery tests.

## History · Phase 11 traffic impact
Compare phase-11/traffic-preview and main with current PRs and checks. Require the scoped traffic preview marker on both compilers and ARM64. Next expose a read-only authenticated preview in both Bengali panels with session, CSRF and stale review protections. Use historical device and owner IDs and display all-date scope. Never infer identity from a reused MAC or treat a preview as approval. Preserve billing, scheduler and recovery isolation. Physical verification remains gated.

## History · Phase 11 paired guest recovery
Check phase-11/paired-guest, main, open PRs and latest checks. Verify guest-durability contains the paired ext4 restart marker and the original payment replay and hot-journal result. #79 confirmed actual ENOSPC and retry. Preserve the separation between browser review and offline recovery. No hardware or firmware activity. The next independent software task is a read-only scoped cleanup impact preview for retained traffic under the database requirement in docs/REQUIREMENTS.md. Preserve billing records, receipt reversals and active scheduler state. No destructive action in the preview. Follow TASKS.md for other open gates.

## History · Phase 11 storage preflight
Check phase-11/storage-preflight, main and PR checks. PR #78 passed the interruption and fresh retry checks. Require the storage preflight marker twice in each billing job and retain paired browser checks. Require the real ENOSPC marker in customer-policy from its private 4 MiB tmpfs. Next verify a guest restart after interrupted paired recovery and preserve published copies across reboot in an isolated image. Never fill the runner root or a real device. Hardware recovery, flash durability and production activation are unverified. Keep all network and firmware gates in place.

## History · Phase 11 interrupted paired staging
Inspect phase-11/recovery-interruption, latest main and CI. Require the child write limit and paired rollback markers in GCC and Clang. The linker wrapper exists only in the private test executable. No physical storage or power loss claim. Next unblocked work is a read-only preflight for storage capacity and private recovery paths before staging, including insufficient headroom, overflow and concurrent changes. Keep the current billing and report listeners separate. No activation, deployment or router access. Hardware checks remain gated.

## History · Phase 11 offline paired rehearsal
Check main, phase-11/paired-rehearsal and current Actions results. PR #76 passed 13 PR checks. Verify the paired staging and rollback marker in both billing jobs and the unchanged paired report browsers. Next test interrupted staging before publication, exhausted storage and safe identification of orphan work directories on disposable files. Keep the review panel read-only. Never auto-promote abandoned copies. Physical recovery, deployment, firmware and activation require separate authorization.

## History · Phase 11 paired report
Resume phase-11/paired-report from da0034e and its latest follow-up. Check latest main, open PR and all Actions including SDK. #75 main run 50971025304 passed 11/11. Verify docs/TESTING.md markers for the paired worker and both browsers. Keep this review read-only. Next rehearse offline recovery to a separate private candidate with stale-review rejection and rollback verification. No arbitrary path, upload or live activation. Preserve all physical access and firmware gates.

## History · Phase 11 paired impact
Inspect phase-11/paired-impact, latest main and CI. Require paired impact, snapshot and zero baseline markers in GCC and Clang, including sanitizers. The next gate is a dedicated authenticated, opt-in paired review adapter separate from the payment-only slot. It must preserve exact byte counts and expose missing or partial coverage, cancellation, stale handles and a bounded lifecycle. Do not grant the payment writer general traffic database access or add activation, network, firmware or upload actions.

## History · Phase 11 paired snapshot
Check phase-11/paired-backup and latest main and Actions. Require paired publication, stale path rejection and independent cold-start markers under both compilers. Continue with a separate read-only paired impact report, showing traffic totals, changed device-days and the partial-day boundary. Do not treat payment-only review as review of a paired archive. Do not install or deploy.

## History · Phase 11 separate traffic history
Inspect phase-11/traffic-history, recent PRs and all latest checks. Require the independent daily history marker in both compiler jobs, including sanitizer runs. #72 passed both PR workflows. Continue with isolated paired ledger and usage consistency checks under one coordinator, failure between copies, and rejection of stale registry changes. Keep the partial-day boundary explicit. No installed services, live activation, network changes, images or hardware claims.

## History · Phase 11 recovery scope
Inspect phase-11/recovery-scope, PR #71, latest main and all CI runs. Require both transports, cancellation, stale restart, receipt totals and offline rollback markers. No activation endpoint. Never apply the exchange fixture to real data. The next unblocked checkpoint is a separate read-only usage-store export and validation exercise with verified scheduler schema and cold-start rules. Do not restore live grants or reuse counters after restart. Browser activation, hardware, firmware and recovery gates remain open.

## History · Phase 11 recovery review
Inspect phase-11/recovery-review, main and all checks. Require both authenticated Bengali backup markers and both compiler jobs. The isolated payment writer can create one local copy and a separate candidate. No file input, activation or replacement. Next extend review coverage to optional portal and accounting tables with explicit exclusions, verify cancellation and restart recovery, and rehearse rollback only on disposable stores. Keep recovery isolated from grants, credentials and live customer data.

## History · Phase 11 private ledger recovery
Check phase-11/ledger-recovery, latest main and associated CI. Require the private ledger marker in both compiler jobs under release and sanitizers. PR #69 passed 11 checks before and after merge. Next add a read-only recovery impact review to compare current and staged customer, ledger, payment and device changes with explicit revision checks. Never activate a restore without separate approval. The trusted private-directory contract is in backend/STORAGE.md. Keep untrusted uploads, secrets and network state outside this interface.

## History · Phase 10 IPv6 restart
Check phase-10/ipv6-restart and latest Actions before continuing. Require both epoch and restarted feed markers in customer-policy. PR #68 main passed all 11 checks. The isolated queue path still needs trusted live inputs and a serialized installer. Next independent work is the Phase 11 offline SQLite snapshot and recovery gate for disposable databases, including consistency under concurrent writes and rejection of damaged or incompatible copies. Do not deploy or touch real data.

## History · Phase 10 IPv6 lifetime
PR #67 passed both CI runs. Verify phase-10/ipv6-lifetime against the latest main and Actions history. Require isolated IPv6 expiry and fresh recovery plus all existing tests. Next harden the trusted IPv6 snapshot handoff against process restart, rollback and torn publication. Preserve strict paired operation, IPv4 continuity in the explicit independent mode, v7.3 and separate personal/management paths. No installed publication, physical offload tests or deployment.

## History · Phase 10 dual-stack downloads
Check main, phase-10/dual-stack-downloads and current PR checks before coding. Require both download markers, four TCP retirement records, old/new rates for both families and the prior UDP tests. After a verified merge, next exercise dynamic IPv6 neighbor ownership under duplicate addresses and delayed NDP after reassignment, then same-port TCP reuse. The current lab pins only the verified pair during the duplicate interval and uses distinct new ports. Verify rollback and unrelated flows. No hardware, offload or installed monitoring claims. Keep WAN, LAN4, recovery and management independent.

## History · Phase 10 lease-file monitoring and UDP return traffic
Check phase-10/lease-watch, latest main and open PRs. Verify the watcher, dynamic ARP and new-owner download markers in customer-policy. This is a private Linux namespace with a controlled file producer, watcher state reinitialization and an IPv4 UDP handover. Next exercise an established TCP download across address reassignment and verify IPv6 return-path ownership changes and stale flows in the same shaping lab. Installed monitoring, guest tc capabilities, offload and hardware still require independent validation. Never change live networks or flash firmware without explicit permission.

## History · Phase 10 direct customer HTTP
Inspect phase-10/customer-http, current head and Actions. Require "PASS isolated portal identity, grace acknowledgment, replay, expiry, bypass and denial" and all prior network markers. Next add atomic reviewed admin portal preferences, template limits and dial target validation, multiline Bengali fields and shared read-only rendering. Keep the customer process separate from admin credentials, bypass active customers, never intercept HTTPS and leave production packaging gated.

## History · Phase 10 billing notices
Resume phase-10/portal-notices. Inspect the exact remote PR and checks, including both SDK jobs after the billing change. Check the native portal restart and browser privacy markers. Next implement a separate customer-only HTTP lab listener using trusted station evidence. Re-resolve before acknowledging, do not accept a browser-supplied MAC or owner, do not intercept TLS and never publish admin routes. Keep deployment gated. Network work outstanding includes automatic lease refresh, offload and a guest with verified traffic-control components.

## History · Phase 10 pre-NAT shaping
Inspect phase-10/nat-shaping and GitHub checks. Verify both the translated source marker and the SHAPING_INVENTORY line. Guest reported tc absent and HTB and flower unobserved. Recheck after any image change. Check the interrupted queue update and renewed caps marker. Diagnose all failing probes from the isolated counters. Next exercise expiry-driven refresh inside disposable namespaces. Prevent stale queue assignments when rates, leases or MACs change. Check interrupted updates, bounded recovery, offload behavior and personal and management independence. Never touch physical equipment or deploy.

## History · Phase 10 shaping identity
Resume phase-10/shaping-identity. Verify current GitHub head and the full checks. Require "PASS shared rates across stations, reversed priorities, independent paths and removal" in customer-policy. Inspect both high and low UDP byte splits, ARM64 bootstrap and sanitizer login timing. Next address NAT-safe upload classification with explicit isolated trust boundaries. Inspect guest kernel support before enabling any guest traffic control. Keep hardware, deployment and live configuration gated.

## History · Phase 10 plan and access review
Inspect phase-10/plan-review and the exact remote head, checks, and current main. Require the Chrome markers "PASS reviewed plan, block, manual expiry and history" on host and native plus storage, sanitizer, guest and SDK checks. Investigate failures before merging. Check both PASS reviewed rates markers too. Check the customer-policy job for the shared rate and removal marker. Next verify independent MACs and actual queue contention, verified lease mapping, NAT, offload and OpenWrt support in isolation. Keep management, personal and recovery paths independent. Preserve the independent personal, recovery and management paths. Hardware and deployment need separate approval.

## History · Phase 10 device bindings
Check phase-10/device-review against GitHub. Require 11 regular and 2 SDK checks, both "PASS reviewed device attach, replace and detach" browser markers and "PASS pending device approval refused after writer restart". Local SOCK_SEQPACKET is denied. Merge only when verified. Next inspect v7.3 plan editing, storage revision and undo rules. Design and test atomic plan changes without losing credit, historical fees or payment identity. Keep installed routes read-only. No deployment or live tests.

## History · Phase 10y–10z
Resume branch phase-10/customer-review. Inspect the latest remote pull request, actual head SHA and all workflows before changing anything. The initial local release and sanitizer admin tests, core service and baseline passed. Look for PASS Bengali enrollment, review invalidation, profile edit and large owner on host and native in the HTTPS job. Check the two SDK jobs and the eleven standard jobs on the final head. Investigate failures before merging. Under the owner's standing authorization merge a verified head only. Next implement reviewed ATTACH, REPLACE_MAC and DETACH with duplicate and cap rejection, restart, history preservation, real authenticated browser tests and no live enforcement. Keep firmware, WAN, LAN4 and physical tests gated. Known gaps include name byte limits, existing plan editing, full emulator parity, production collection, shaping, portal, backup and recovery.

## History · Phase 10v–10x
Branch phase-10/receipt-details. Check latest head, atomic receipt tests, both Chrome method markers and SDK jobs. Next implement reviewed customer creation and profile edits in the separate lab using registry_change. Include Bengali names, phone, fee, grace, expiry, credit and cap validation, conflict handling and tests that protect the personal network. Do not expose writable routes in the installed panel.

## History · Phase 10s–10u
Branch phase-10/collection-ledger. Check the remote SHA, both Chrome receipt markers, C collection tests on GCC, Clang and ARM64, guest and SDK runs. Next bind payment method and optional reference to the reviewed transaction. Store metadata atomically, retain legacy rows without invented values, support method/reference lookup and verify rollback after failed writes. Keep the writer isolated.

## History · Phase 10p–10r
Branch phase-10/payment-panel. Check both Bengali review Chrome markers and the SDK checks on the exact remote SHA. Next review the original collection and receipt controls and implement a bounded, authenticated collection list with corrections and reversals distinguished from revenue. Keep the separate writable lab isolated and preserve the read-only package. No hardware or deployment changes.

## History · Phase 10l–10o
Branch phase-10/reviewed-payments from 781214e. Require reviewed payment and socket crash markers on all three Linux builds plus both SDK jobs. Next add isolated browser review and explicit confirmation with both transports and recovery from uncertain outcomes. Keep the writer and reader separate, no installed routes. Verify the latest ledger before retry and preserve Bengali confirmation wording.

## History · Phase 10h–10k
Branch phase-10/billing-history. Verify the exact published SHA, both Chrome billing and preview markers, OpenWrt guest restart and both SDK jobs. Next add a separate opt-in disposable payment writer with revision, date, exact terms and durable retry checks. Never promote the report reader to a writer. Confirm corrections and reversals before any browser mutation. Physical target and deployment remain gated.

## History · Phase 10e–10g
Branch phase-10/traffic-navigation. Check both range navigation markers and the leap-month regression in Actions. Next expose read-only ledger history and credit for an authenticated active customer through both isolated report transports. Require exact revision IDs, corrections and reversals. Keep mutations, deployment and physical tests gated.

## History · Phase 10c–10d
Branch phase-10/device-identity from af9a8b1. Verify both Chrome binding markers, regression and SDK jobs on the latest SHA. Next add bounded calendar navigation and precise readable usage amounts to the shared panel. Preserve decimal strings, coverage flags, current/previous shortcuts, owner isolation and one active walk. No package report route or hardware changes.

## History · Phase 10b
Branch phase-10/device-reports. Verify both device timeline Chrome markers. Next connect registered MAC addresses to device reports without losing historical device access. Production ingestion and hardware gates remain open.

## History · Phase 10a
Branch phase-10/customer-search. Check the mobile search markers in both panel transports and all SDK jobs. Next connect device-level usage drill-down in the isolated report UI. Retain production collection and hardware gates.

## History · Phase 09z
Branch phase-9/counter-ingestion. Require both raw meter and live stream markers. Next start the read-only customer UI in 10a. Keep on-device periodic collection, speed limiting and hardware gates open.

## History · Phase 09y
Branch phase-9/report-supervision after #39. Require both procd recovery and supervised stop markers, report HTTPS and all applicable jobs. Next review the gap between the isolated scheduler and a real collector. Prioritize durable counter ingestion, restart and continuity before enabling packaged reports. No physical tests or firmware without owner approval.

## Phase 09x history
Branch phase-9/persistent-reports after #38. Verify the PR head and all applicable checks. Next test automatic report worker supervision and recovery with the existing guest suite. Keep the production route disabled until service and collector integration are proven.

Owner instruction for Kahaf-OS on 21 December 2026: after all applicable checks pass on the current PR head, merge and proceed without repeated approval prompts. Obtain explicit permission before real router changes or firmware flashing. Keep updates concise.

## Phase 09w history
Branch phase-9/guest-https after #37. Check the PR for the verified SHA, guest evidence and SDK results. Reuse the existing guest and browser suites. Next address the production data path from persistent accounting to the managed read worker, with migration and missing-store behavior tested together. Keep packaging gated until the data path is verified. No deployment or merge without approval.

## Phase 09v history
Continue phase-9/native-reports after #36. Require native Chrome and guest adapter markers plus eleven green jobs. Next exercise the complete native HTTPS path inside a management-isolated OpenWrt guest, including customer-side denial and worker restart. Keep production packaging gated. Separate approval before merge.

## Phase 09u history
Continue phase-9/guest-reports after #35. Require all eleven jobs and REPORT_GUEST_PASS in guest-durability. Keep the APK unchanged. Next verify a native management adapter translating usage pages with the same authenticated session in isolation. No live deployment or merge without approval.

## Phase 09t history
PR #34 merged at fbc694577f5f6cb584df1a3ca9edcdb3a5ffc5d1. Continue phase-9/browser-reports until separately approved. Read docs/ARCHITECTURE.md and follow docs/TESTING.md. Require eleven jobs including the report HTTPS Chrome marker, GCC, Clang and native ARM64 socket checks. The browser lab is host-only.
Next test report delivery in an isolated OpenWrt guest with the private management boundary, worker failure and session invalidation. Keep the APK and hardware gates in place. No live ports.

## Phase 09s history
PR #33 merged at 375a1e7c3fb94c215c83a90a5ff4497172f3f1c3. Continue phase-9/private-reports until separately approved. Read docs/ARCHITECTURE.md and follow docs/TESTING.md. Run bash tests/check.sh and bash tests/policy/report_service.sh on a non-root Linux runner. Verify all eleven checks at HEAD, especially both report markers in GCC, Clang and native-arm64. Keep service and state separate from installed services.
Next test isolated browser-to-report delivery over loopback HTTPS using a single coherent session, strict origin and CSRF checks and no caching. Do not introduce a second production login or expose the private socket. Preserve v7.3, package and hardware gates.

## Phase 09r history
PR #32 merged at 0450fe53f10f0d1e9751c792c0a57e6e7ae9efd3. Continue phase-9/device-pages until separately approved. Read docs/ARCHITECTURE.md and follow docs/TESTING.md. Run bash tests/check.sh and bash tests/policy/rollup.sh. Verify eleven hosted jobs at HEAD including both compilers, ARM64 and measured guest device pages across all periods. Keep pager state private to the dedicated reader.
Next test authenticated, read-only report delivery through an isolated native service. Bind cursors to the session and customer, enforce expiry and response limits, and preserve exact integer values. No deployment or live changes.

## Phase 09q history
PR #31 merged at 6da516e3400a6b24e5293702d064c607927dc99e. Continue phase-9/usage-reports until separately approved. Run bash tests/check.sh and bash tests/policy/rollup.sh. Read docs/TESTING.md and verify eleven jobs at the exact PR head. Check both compilers for calendar parity, measured-zero and overflow tests. Check shared-ipv6 for measured guest reports and all stale-reply drops. See the CI dependency note in BUGS.md.
Next exercise paginated device breakdowns and reconciliation with account totals across replaced and retired bindings before adding an authenticated service endpoint. Do not change the frozen UI or production network.

## Phase 09p history
PR #30 merged at cc5a40a89fee351dcca69ddf0be54882b71a5a00. Continue phase-9/usage-retirement until separately approved. Run bash tests/check.sh and bash tests/policy/rollup.sh. Follow docs/TESTING.md and verify eleven hosted checks at HEAD. Require the interrupted MAC transfer and dated gap markers in both compiler logs, scheduler wakeup, guest midnight delivery and all four stale-reply drops.
Next test bounded read-only usage reports for devices and customers by day, week, month and year. Carry incomplete or overdue evidence into the results. No automatic pruning or real router integration.

## Phase 09o history
Check the absolute scheduler wakeup marker in both compiler logs for USAGE-04.
PR #29 merged at 54d658dcea4efa66da192c9b7bdc8f9b55839bb9. Continue phase-9/usage-scheduler until separately approved. Run bash tests/check.sh and bash tests/policy/rollup.sh. Follow docs/TESTING.md and check all eleven jobs at HEAD. Require the scheduled capture and guest midnight markers, LAB-12 counters and ARM64 logins.
Next exercise controlled retirement and removal of streams, recovery when ownership changes during pending delivery and explicit reporting of missing midnight evidence. No automatic estimates, pruning, firmware or live changes.

## Phase 09n history
Check LAB-12 in shared-ipv6. Keep the loss and transfer TCP pairs independent and verify all four stale-reply counters.
PR #28 merged at 54663f601718089a4cd45ff1f7bf288efdf479f2. Continue phase-9/usage-continuity until separately approved. Read docs/ARCHITECTURE.md and follow docs/TESTING.md. Run bash tests/check.sh and bash tests/policy/rollup.sh. Check all eleven jobs at HEAD, including both compilers, ARM-01 timing and shared-ipv6 guest intervals mapped through the read-only registry.
Next test a collector scheduler with durable pending batches, missed midnight handling and final samples before binding changes. Keep tests isolated and preserve deployment and recovery gates.

## Phase 09m history
Monitor ARM-01 timing in native-arm64 after the instrumented login deadline change. See BUGS.md.
PR #27 merged at 97f23a94f54b73885b34d24894cce628225f6853. Continue phase-9/usage-rollups until separately approved. Run bash tests/check.sh and follow docs/TESTING.md. Check all eleven hosted jobs at the exact head, especially both compiler runs and shared-ipv6. Look for the persisted measurement replay after handover.
Next test trusted ownership and epoch changes across collector restarts and replacement, including a Dhaka midnight boundary. Keep the ledger separate from billing and the native package. Hardware, recovery, offload and network gates remain.

## Phase 09l history
PR #26 merged at 39fd5e59c8c2a256180bec4446558a3dbca51a3a. Continue phase-9/usage-counters until merged with separate approval. Run bash tests/check.sh and follow docs/TESTING.md. Require eleven checks at HEAD, including mark_conflict, exact customer byte deltas, EXHAUSTION_RECOVERY_PASS and MARK_RESTART_PASS.
Next persist per-device and account deltas transactionally with reset, replay and daily aggregation tests. Keep deployment gated on full mark coordination, physical offload and recovery.

## Phase 09k history
PR #25 merged at 0c6eb812fcfeaa6b267b4ee4214eb9d8534dc6b3. Continue phase-9/grant-restart until merged with separate approval. Run bash tests/check.sh and follow docs/TESTING.md. Require eleven checks at HEAD, including GRANT_RESTART, HANDOVER_PASS, MARK_RESTART_PASS and both idle UDP probes.
Next assess overlapping mark users and allocation exhaustion before production integration. Continue customer accounting and speed limit work in isolation. Maintain hardware gates.

## Phase 09j history
PR #24 merged at fac668b18ea01fd958f2bdaa04da9e3d445eafe6. Continue phase-9/flow-handover until merged with separate approval. Run bash tests/check.sh and follow docs/TESTING.md. Check eleven hosted jobs at the latest SHA, including HANDOVER_PASS, both DHCPv6 clients, DOWNSTREAM_PASS, DISK_RECOVERY_PASS and COLD_BOOT_PASS.
Next investigate safe generation allocation across service restart, stale records and mark coexistence before integration. Keep hardware recovery and offload gates intact.

## Phase 09i history
PR #23 merged at a893517d2dd386d80c79ae6785f8b8142d889131. Continue phase-9/shared-ipv6 until merged with separate approval. Run bash tests/check.sh, bash tests/policy/grant6.sh and the isolated tests in docs/TESTING.md. Require eleven checks at HEAD, including shared-ipv6, SHARED_IPV6_PASS, COLD_BOOT_PASS, DOWNSTREAM_PASS and DISK_RECOVERY_PASS.
Next evaluate stale return traffic when a previously permitted address moves to another permitted station. Keep IPv6 evidence collection, AP identity, offload and hardware recovery gated. No live deployment.

## Phase 09h history
PR #22 merged at 6022f36f18e85988d9cc896f55f4e6bc950d33f9. Continue phase-9/guest-durability until PR #23 is merged with owner approval. Run bash tests/check.sh and follow docs/TESTING.md. Require ten checks, both CUT markers, DISK_RECOVERY_PASS, DOWNSTREAM_PASS and COLD_BOOT_PASS at HEAD.
Next test IPv6 turnover and withdrawal on a shared link with multiple stations before enabling forwarding. Keep target storage, physical power loss and recovery gates open. No live changes.

## Phase 09g history
PR #21 merged at 2754651187c33acdc4b64fb4ba3249eb42598987. Continue phase-9/cold-boot until merged with owner approval. Require nine checks on the latest commit. Follow docs/TESTING.md and inspect openwrt-policy for retained SQLite decisions, BOOT_CHANGED, boot_replay, boot_retired, boot_empty, boot_bound, guest upstream SLAAC and COLD_BOOT_PASS. No hardware or package changes.
Next test guest-local persistent storage and downstream DHCPv6/SLAAC attribution before enabling customer IPv6. Preserve gates 04 and 08b.

## Phase 09f history
PR #20 merged at 2172f54a14701b789c23a94521576ebea981bb54. Continue phase-9/binding-evidence until PR #21 is merged. See docs/TESTING.md for policy/source.c, tests/policy and checks.yml. Require nine green checks on the exact SHA including ipv6-evidence, both compiler jobs, guest NTP correction, wrong_identity, retired_identity and WATCH_RESYNC_PASS. No changes to deployed networks or packages.
Next verify fresh boot behavior from a retained disk fixture and invalidation of persisted grants. Bring IPv6 evidence to the guest before considering deployment. Keep recovery task 04 and hardware offload gated. Require owner approval before merging.

## Phase 09e history
PR #19 merged at 43ee4e218e01a3edb0ce4268ccfcf8b2cc9e9acf. Work from phase-9/lease-watch while PR #20 is open. Require the latest eight jobs, including both compilers and WATCH_RESYNC_PASS from openwrt-policy. Run bash tests/check.sh and follow docs/TESTING.md for tests/policy and policy/. No target installation. See BUGS.md for the supervision test fix and trust assumptions.
Next 09f should verify source identity and a consistent snapshot boundary, real time synchronization and IPv6 ownership evidence in an isolated guest. Keep customer policy away from personal and management interfaces. Wait for separate owner approval before merging.

## Phase 09d history
PR #18 merged at 90225c691189a832e3c4496e4fc99df84259a50e. Continue phase-9/dhcp-bindings until PR #19 is merged. Changes are in policy/, tests/policy, checks.yml and docs. Read docs/TESTING.md, STATUS.md, TASKS.md and BUGS.md. Run bash tests/check.sh and the isolated guest suite on disposable Ubuntu. Check HEAD and all eight jobs. Require DHCPv4 bound, duplicate_ip, duplicate_mac, malformed and dhcp_pass plus both compiler tests. No deployment or further merges without owner approval.
Next 09e should exercise a persistent consumer of authoritative events inside the guest, invalidation on producer restart, time synchronization and stale event recovery. Separate IPv6 validation is required. Preserve management and personal connectivity.

## Phase 09c history
PR #17 merged at 7c1c2161380708f2454c407eae597d6ac148cd03. Continue phase-9/shared-bridge until PR #18 is merged. Read docs/TESTING.md, TASKS.md and BUGS.md. Changes are in tests/policy, the checks workflow and docs. Run bash tests/check.sh and bash tests/policy/openwrt.sh on a disposable runner. Require all eight checks at HEAD including both dedicated and shared modes in openwrt-policy. Look for withdrawn, reassigned and shared_pass.
Next 09d should validate the source of live address bindings, stale updates and ownership conflicts in isolation before enabling any live policy. Keep hardware and personal networking gates intact. No PR merge without separate owner approval.

## Phase 09b history
PR #16 merged at d110364a177571fa40a2ff41cca01f5dd0152c68. Continue phase-9/openwrt-forwarding until PR #17 is merged. See docs/TESTING.md for tests/policy and .github/workflows/checks.yml. Run bash tests/check.sh and verify all eight PR checks including openwrt-policy on the latest SHA. Local records, billing, storage and admin tests passed with the existing SQLite and ptrace limits. Only the hosted job covers the guest.
Next test shared customer interfaces and binding changes without trusting per-link reverse mapping. Keep hardware offload and recovery gated. No branch merge without owner approval.

## Phase 09a history
PR #15 is merged at f19edabcc01ac9d71f84c54fadc0aa3609e67e11. Continue phase-9/customer-policy until merged. Read docs/TESTING.md, TASKS.md and BUGS.md. Run bash tests/check.sh and bash tests/policy.sh on a disposable Linux runner. Check the exact PR head for all seven jobs, including initial, cutoff and renewed packets in customer-policy. Changes are limited to tests, checks workflow and documentation. No SDK changes.
Next extend testing to an isolated OpenWrt guest and verify firewall reload and stale flow handling. Keep physical gates 04 and 08b. Do not merge a new PR without separate approval.

## PR #15 history
PR #14 merged at d54f119368755e41c16179536a7ecc4bbd2691b5. Continue phase-5/browser-enrollment until merged. Check PR #15 HEAD, diff and exact run logs on GitHub. Do not merge without owner approval. Read openwrt/ENROLLMENT.md, STATUS.md, TASKS.md and BUGS.md.

This branch changes native/panel, the guarded worker command, package assets and version, the upgrade source, browser and guest tests, regression tests and docs. Follow the reproduction steps below with the previous checkout from PR #14. Require all eight PR jobs. Check both KAHAF_ENROLLMENT_PASS markers and the old-password and rotated-certificate tests. Keep the code and certificate delivery channel outside the public UI.

Next proposed checkpoint is a disposable customer forwarding lab for task 09. Keep task 04 and 08b blocked pending independent recovery and hardware approval. No real interfaces, LAN4, AX12, firmware or owner computer access.

## PR #14 history
PR #13 merged into main at dd70ee855da325a8d6bd115fd8f4336ac19130f8. Use phase-5/clean-install until merged. Review [PR #14](https://github.com/devtanvirul/Kahaf-OS/pull/14), HEAD and latest job logs. Owner approval is required before merge.

Read openwrt/INSTALL.md, STATUS.md, TASKS.md and BUGS.md. Changes span the native TLS identity helper, worker CLI, host build, package staging, SDK workflow, guest installers and tests. Reproduce the existing regression commands below and run bash openwrt/sdk.sh install on a disposable runner with the previous checkout pinned by the workflow. Require both guest modes, browser checks, default-off checks, trust rejection and removal with data retention. Keep test credentials out of logs, commits and artifacts.

Next, plan trusted browser-based initial enrollment and recovery on an isolated guest. Do not expose unauthenticated setup over a shared network. Keep task 04 and physical 08b gated. Do not touch LAN4, WAN, AX12, owner devices or firmware.

## PR #13 history
PR #12 merged at 037bf6b683c6e974a040d8234a56914c3aef450a. Work on phase-5/native-tls until merged. Verify HEAD, diff, approval and latest Actions on GitHub. Read openwrt/HTTPS.md and the latest STATUS first. Changes cover native/panel, management binding, OpenWrt package and guest, tests, SDK CI and documentation. The deployed paths are represented only inside the disposable guest. Require owner approval before merging.

Reproduce on a disposable Actions runner with bash tests/check.sh, tests/browser.sh, tests/billing.sh, tests/storage.sh, tests/admin.sh, tests/native.sh, tests/https.sh and openwrt/sdk.sh using bash for each. Also run the management-isolation job in checks.yml. Require both native TLS address families on Linux, a verified certificate and routed customer denial in the guest, Chrome through guest HTTPS across worker recovery, KAHAF_PANEL_RECOVERY_PASS and KAHAF_LAB_PASS. Keep generated secrets, console fixtures and ramdisks private.

Next independent lab task is install-time provisioning, dependency resolution, disabled fresh install, certificate lifecycle, upgrade and removal in a clean guest. Keep task 04 and physical 08b blocked until separately authorized. Preserve LAN4, AX12, the WAN and owner access. No real-network test or firmware publication.

## PR #12 history
PR #11 merged at e3c6e5e43eeaf7d0c63d9e41be454f802698aba8. Continue phase-5/native-panel until merged. See native/panel/README.md. Check hosted https for PASS Chrome CGI panel and filogic for two KAHAF_PANEL_READS plus KAHAF_PANEL_RECOVERY_PASS and KAHAF_LAB_PASS. Next 08a.4 is a dedicated management TLS endpoint in the guest. Keep network and hardware gates closed.

## Previous checkpoint
PR #10 merged at f26a05fcc066db8712c81fa116719b679eacac75. PR #11 on phase-5/procd-panel adds openwrt/lab and the host panel transport. Check for KAHAF_AUTO_RESPAWN and KAHAF_LAB_PASS in filogic and PASS Chrome panel in https. See openwrt/SERVICE.md, openwrt/README.md, native/README.md and firmware/README.md. Run bash tests/check.sh, tests/browser.sh, tests/billing.sh, tests/storage.sh, tests/admin.sh, tests/native.sh and tests/https.sh individually with bash. Use bash openwrt/sdk.sh on a disposable Linux build host only. Verify latest hosted job logs and PR discussion.
After green CI, task 08a.3 is a target-native management adapter with an authenticated read round trip in the isolated guest. Do not package the Python harness. Keep physical testing gated by task 04. Preserve LAN4 and personal internet. Never publish real state or credentials.
## Record at each handoff
Branch / last verified commit before this change / modified paths / commands and results / untested cases / outstanding decisions / next exact task. Report the new SHA to the owner after push. Unpushed cloud edits may be inaccessible to another session.

## Browser-only transfer
If the policy lab PR is open, use phase-9/binding-evidence as the starting point. Once merged, start from updated main. Read the PR discussion and latest Actions results. If a later work branch exists, use the last pushed branch and SHA supplied by the owner instead. Confirm your checkout contains this file. If access is read-only, say so before claiming any remote changes.

Copy this into the next chat:

> Continue Kahaf OS from the latest pushed checkpoint on the selected branch. Read CLAUDE.md, AGENTS.md, HANDOFF.md, STATUS.md, TASKS.md and BUGS.md. Report HEAD and current checks. Run bash tests/check.sh. Address any failing foundation checks first. Otherwise start the next unblocked task in a separate branch. Keep the approved emulator unchanged. Do not touch the live network or publish firmware. Before stopping, update the handoff, tests and status and report the pushed commit and PR link, or explicitly list unpushed changes.
