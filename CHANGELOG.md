## Phase 12 · The customer page inside the panel in its right colours 0.71.1-r1

Reported by the owner on 2027-01-02, see PREVIEW-LOOKS in [BUGS.md](BUGS.md).

- **Portal preview** and **Portal texts** in the panel show the customer page as customers see it: white letters on the dark buttons, the contact number in its normal size, a light ring behind the days that are left, the coloured label of a MAC address, every field of the payment form.
- The rings of the days left in the customer list have a light tone of their own colour behind them too, asked for by the owner.
- The pages that customers see did not have these faults and are unchanged. No table, setting or rule changed.

## Phase 12 · A new look for the panel and the customer page 0.71.0-r1

Asked for by the owner on 2027-01-02 after an emulator of it, see [docs/PREMIUM.md](docs/PREMIUM.md).

- **New look of every page of the panel and of every customer page**, light and dark, on a phone and on a computer. Pages, buttons, rules and data are the same as before.
- **One moving picture for both**: a satellite sends the internet to a dish, a line brings it to a house. It follows the time of day. Without internet the waves turn red and are lost.
- Each sum and each part of the router has its own colour. Lighter English letters, a Bengali font that is the same on every phone.
- The warning about another router on the customer network is one line that opens on a tap, not half a page.
- The customer page no longer says which sites stay open after expiry. They stay open as before.
- The router itself gives out the pictures and fonts, about 580 KB in the image. Nothing is loaded from elsewhere, so the customer page is complete without internet.
- The customer page serves twice as many connections at a time.
- App 1.4.0 is unchanged. It opens the panel of the router, so the new look shows there by itself.
- No table, setting, file or saved payment changed. Going back to 0.70.0 needs nothing.

## Phase 12 · Any amount for unpaid months 0.70.0-r1

Asked for by the owner on 2027-01-01, see [docs/PAY-NEXT-MONTH.md](docs/PAY-NEXT-MONTH.md).

- **Pay** and **Collect** open one short form when whole months are due: type what the customer gave, for example 375 of 800. It shows up to which day that pays, what stays due and the last day with internet, and saves all of it with one press. For any number of months.
- The last day is filled in: the day agreed on, else the next 5th. It can be changed.
- **Changed rule:** months without internet stay due when the owner chooses a day with "Pay next month", in the panel and in the Telegram bot. Before, those days were left out without a question. A tick in the panel still does that.
- Credit worth whole months clears the oldest ones at once. Before, a customer with two months and one of them paid as credit still saw "2 months due".
- Part of a month shows as days on the customer page and in the panel, 30 days to a month.
- The line "Pay next month" on a customer follows every change of the plan.
- The guide in Bengali has a part about taking bills.
- In the grace period a phone sometimes did not get the notice page when it joined. Fixed.
- Tests: the OpenWrt build tools are kept for every pull request, and a slow server gets 35 minutes instead of 25.
- No table, file or saved payment changed. Before going back to an older version see "Rollback" in docs/PAY-NEXT-MONTH.md.

## Phase 12 · A new LuCI page after a firmware update 0.69.1-r1

Seen by the owner on 2027-01-01: after the update to 0.69.0 the browser still showed the old page under **Services > Kahaf OS**, without "Backup of everything". An Incognito tab showed it.

- After every new image the browser fetches the LuCI pages again.
- "Backup of everything" says so when the router does not answer, instead of staying empty.
- A guide in Bengali with pictures, from the cables and the PPPoE line to every switch of the panel, the copies in Google Drive and the way back, docs/SETUP-BN.md and .pdf, asked for by the owner. Every release carries it from now on.
- Nothing else changed. Going back to 0.69.0 needs nothing.

## Phase 12 · Copies of the whole router in Google Drive 0.69.0-r1

Asked for by the owner on 2027-01-01: everything on the router twice a day to the owner's own Google Drive, by itself, secure, and back after a reset from one file, with a release to install. See [docs/DRIVE.md](docs/DRIVE.md).

- **LuCI, Services, Kahaf OS, "Backup of everything"**: a script for the owner's own Google account, its address and a passphrase. From then on a sealed copy goes to Drive at 03:10 and 15:10 Dhaka time.
- The copy holds all settings, customers, payments, usage, customer pages and passwords. It is encrypted on the router. The router cannot read or delete anything in the Drive.
- **"Restore from a backup file"** brings a fresh router of the same model back to that state and restarts it. It shows first what the file holds. A restore that cannot be finished is taken back.
- The Overview shows a box when no copy has arrived for 36 hours. Backups names the last one.
- Off until it is set up. No table, billing rule or customer page changed. Going back to 0.68.0 needs nothing.

## Phase 12 · The owner's order of the Overview, and today's data in the list 0.68.0-r1

Asked for by the owner on 2027-01-01, see [docs/ORDER.md](docs/ORDER.md).

- **Overview** in the order that the owner gave: customers and devices, this month, customer speeds, needs attention, top customers, router health, network ports. Today's tasks, recent activity, router traffic and the details of the router follow.
- **The six boxes with the state of the router are gone.** A box appears above everything only for a fault, for example a line that is down or a clock that is not synchronized, and leads to its page.
- **Customers**: each line shows what the customer used today, from the same reading as the open customer. A line without this reading shows a dash, not zero.
- No table, file, setting, billing rule or customer page changed. Going back to 0.67.0 needs nothing.

## Phase 12 · The order of the pages, and a fast start 0.67.0-r1

Asked for by the owner on 2026-12-31, see [docs/ORDER.md](docs/ORDER.md). Colours, picture, billing rules and the owner's words stay.

- **The panel opens in seconds over a slow link.** One connection takes many requests and four reads answer several questions at once. With a made-up link of 200 ms the Overview is complete after 2.6 seconds instead of 28.9. The owner reported it for ZeroTier on mobile data.
- **Overview**: health of the router in one row, then today's tasks and "Needs attention", then the live graph. Every box opens the list or setting behind it. The counts are much smaller boxes.
- **Customers**: search, filters, sort and groups together. Closing a customer leads back to the same place in the list. "Add customer" does not jump while the devices load.
- **Devices**: the counted data of each device in a period or since the records began, with the link to its customer. No record and zero are told apart.
- **Usage charts**: the whole period with axes, units, legend and totals, a table of the same numbers, and signs for missing, incomplete, coming and zero parts.
- **Billing**: collect first, then reports and expenses, then settings and rare steps.
- **Backups**: the newest copy and what a copy holds stand at the top, restore is a part of its own. The text now says what a copy does not hold: the owner's words, the Bangla QR, the password of the panel, the network settings and the usage history.
- **Bangla QR and Portal texts**: preview, state and Save together, "Not saved yet" beside the editor, a preview opens the matching texts.
- **Router test, Network, System, Database, Firmware update**: result first, named parts, a direct way to the page that solves a fault, "Undo edits" beside Save.
- **Customer page**: smaller picture, the amount and the QR in one screen, details of the bill fold, two columns on a computer.
- No table, file or setting changed. Going back to 0.66.0 needs nothing.
- Tests: many requests on one connection, the bundled reads against the single ones, the order of the pages. The test of the bot failed on the first day of a month and does not any more.

## Phase 12 · The owner's audit 0.66.0-r1

Asked for by the owner on 2026-12-31, see [docs/MONTHLY.md](docs/MONTHLY.md) and, for the firmware, [docs/IMAGE.md](docs/IMAGE.md).

- **Firmware update** writes the .bin from the panel: password, test by the router's own sysupgrade, backup of the records, settings kept.
- **Billing**: monthly bills without an extra charge for overdue days, one billing day and one last day of grace. "Use the recommended settings" fills all of it in one press. Until the owner saves this, every price rule stays as it was. Began as #199, reviewed and corrected here.
- **Billing summary** for any month: collected, expected, collection rate, discounts, and what is open now: outstanding, previous dues, promised, advance balance. Each number opens the customers behind it.
- **Collection list** with search, 16 filters, groups, last payment and CSV. It reads eighteen accounts per request instead of three.
- **Payments**: any number of months, a preview with what remains, a warning when a reference was used before. After a part payment the money waits as credit, and one press keeps the internet on for as many days as it is worth.
- **A receipt can be corrected**: method, date and reference, with a reason. The first details stay on record. A receipt can be printed in Bengali.
- **An open customer has tabs**: Overview, Billing, Payments, Devices, Usage, Activity and Notes. Notes hold a group, the connection, access point, area and an internal note.
- **Several customers at once**: also extend by days, billing day, speed limit, group and note, with the old and new values before anything is saved. Undo for the plans.
- **Devices**: a name of your own for every device, move to another customer, replace, warning for a private address, history.
- **Network conflicts** are remembered over restarts: which device, where, how often, first and last time, and what to do.
- **Requests of customers** carry the payment method and the transaction ID. A transaction ID that was used before is marked.
- **Overview**: this month, today's tasks and recent activity.
- **Backups**: the router makes a copy by itself every day and keeps two. The panel says when this stopped and when the last download is long ago.
- A firmware update that is tried several times saves the records once, so it pushes no older backup out. Notes, corrected receipts, prices by month and device names count when the panel compares a copy with the live records.
- **Business report** by day, month and customer, with CSV and print, expenses, refunds and discounts.
- Sign out everywhere, up to four browsers at once, and how many are signed in.
- The browser keeps the scripts and styles of the panel and asks only whether they changed, so a reload over a slow link sends almost nothing.
- An upgrade changes no record. New tables come with the first entry that needs them. 0.65.0 and older read the records as before and ignore the new tables.
- In the grace period a phone could be led to the notice page once more right after it was done with it. Fixed.
- Tests: the downloads of the build tools go on where a slow mirror stopped.

## Phase 12 · Devices at home and of guests 0.65.0-r1
- Devices has three networks now: Customers, Home and Guest. Home is every device on the owner's own network, by Wi-Fi or cable, Guest every device on the guest Wi-Fi. Asked for by the owner on 2026-12-29.
- Each shows the name that the device gives, MAC address, IP address, Wi-Fi or cable, and whether it is online. Search, "Online now", "On Wi-Fi" and "On cable" work there too. A phone of a customer that is on one of them carries the name of its customer.
- To look at only. These devices need no plan, are not counted, limited or blocked, and the counts on the Overview stay those of the customer network.
- Records and settings do not change. Going back to 0.64.0 needs nothing.

## Phase 12 · Your own words on the customer pages 0.64.0-r1
- New page "Portal texts": every text and button that a customer sees can be changed, with a live phone beside it, see [docs/PORTAL-WORDS.md](docs/PORTAL-WORDS.md). Asked for by the owner on 2026-12-29.
- New: a WhatsApp button on the customer pages. It opens the number or link that the owner sets, on the pages that the owner chooses, and can be changed at any time.
- The days left are a ring in place of the small boat: green, orange in the last three days, red on the last day. The same ring stands in the lines of the customers.
- No boat in the panel any more, neither in the live graph nor in the pictures. The logo and the picture on the customer pages keep theirs.
- The counts above the customers and on the Overview are boxes in a grid, two beside each other on a phone. Each still filters the list.
- The previews of the panel are now drawn by the router with the same code as the real page, so they cannot differ from it.
- No billing rule or record changed. Going back to 0.63.0 needs nothing, it shows the standard words.

## Phase 12 · The river 0.63.0-r1
- New design for the whole panel, the sign-in page and every customer page, asked for and approved by the owner on 2026-12-29, see [docs/RIVER.md](docs/RIVER.md). It is released in place of 0.62.0, which was never published and is contained here.
- Overview: the live download is the water of the river, with the boat at the newest reading.
- Customers: one line each with the days left, the speed, Pay and Open. Open shows a sheet with all actions, on a phone from below.
- Customer pages: the bill is a ticket, a small boat shows what is left of the month.
- App 1.4.0 in the same colours, with the boat as its icon. Older versions of the app keep working.
- No feature, rule, request or record changed. Going back to 0.61.0 needs nothing.

## Phase 12 · The waterfront look 0.62.0-r1
- New look for the panel, the sign-in page and all customer pages, after the design that the owner supplied on 2026-12-29: navy, blue and mint in place of the greens, and two friends on their phones beside a river. See [docs/WATERFRONT.md](docs/WATERFRONT.md).
- The picture follows the time in Dhaka: morning from 06:00, afternoon from 16:00, night from 19:00. It is drawn from paths in the page, so it needs no file, no font and no internet.
- On phones: larger touch targets, one search field in full width on Devices, and no page wider than the screen from 320 px on.
- The scripts of the panel are shortened when the package is built (openwrt/pack). The packed pages of the panel take 134 KB instead of 152 KB, a customer page 1.5 KB less.
- App 1.3.0: the same navy, blue and mint for its bar, icon, first pages and App settings, in light and dark. App 1.2.0 keeps working.
- Fixed: LuCI from outside counts as off only when it does not answer any more. Before, the page could say so a moment too early.
- No feature, rule, request or record changed. Going back to 0.61.0 needs nothing.

## Phase 12 · A Telegram bot for the owner 0.61.0-r1
- New: customers in Telegram, see [docs/TELEGRAM.md](docs/TELEGRAM.md). Lists, search, payments with correction and reversal, Pay next month, payments to check, plan, speed, devices, guest codes, data usage, delete, and Add customer. English, one message that changes in place, one Confirm before every change.
- The bot answers one linked Telegram account and nobody else. The token is entered on the System page. No port is opened, and ZeroTier is not needed.
- Smaller: the pages of the panel were in the package twice, plain and packed. Now only packed, and without comments. The pages work as before.
- New dependency: ca-bundle, which OpenWrt images have already.
- Records do not change. Before going back, press "Disconnect bot", and before going back to 0.59.0 also end the agreements of "Pay next month".

## Phase 12 · Pay next month 0.60.0-r1
- New: "Pay next month" for a customer in the grace period or after expiry, see [docs/PAY-NEXT-MONTH.md](docs/PAY-NEXT-MONTH.md). After a call the owner chooses the last day with internet. Until then the payment page comes as in the grace period, after it the line is off.
- The customer page shows how many months are unpaid, each with its dates and price, the total and "বিল দেওয়ার শেষ তারিখ". Every month that has begun is due in full, without extra days.
- A part of the bill clears the oldest months and keeps the chosen day. When everything is paid, the days that the line was off are added.
- New list "Paying next month" on Billing: change the day, turn off now, or back to the usual grace days.
- After a payment the customer page says "বিল পরিশোধ হয়েছে".
- App 1.2.0: light, dark or like the phone, under App settings, Appearance. It holds for the app and for the panel in it. App 1.1.0 keeps working.
- Records keep their form. **Before going back to 0.59.0, end these agreements**, see Rollback in the same document.

## Phase 12 · Pay by Bangla QR 0.59.0-r1
- New: the owner's Bangla QR on the customer page, in the grace period and after expiry, with the bill, the payee and three steps, see [docs/PAYMENT-QR.md](docs/PAYMENT-QR.md). Any app that reads Bangla QR can pay. Off until a QR is saved on the new page "Bangla QR" of the panel.
- New: "টাকা পাঠিয়েছি". The customer writes the name, the amount and the last four digits of the sending number. The owner compares them with the SMS under "Payments to check" on the Overview and presses "Received, turn on" or "Not found". A request alone never turns the internet on.
- Less than the bill waits as credit. The whole bill of the evening before still pays when the owner confirms it the next day.
- New: "Open after expiry". bKash, Nagad and WhatsApp text for registered customers whose plan has ended, at 64 to 512 kbps for each device, and further website names. Off until switched on. Everything else stays closed.
- The customer page no longer says "Kahaf OS", only a network name that the owner chose. The picture at the top fills the whole head.
- App 1.1.0 notifies when a customer says that the bill is paid. App 1.0.0 keeps working without this.
- Records do not change. Going back to 0.58.0 needs nothing, it ignores the QR and the open requests. The backups of the panel do not hold these two.

## Phase 12 · An app for the owner's phone 0.58.0-r1
- New: Kahaf OS for Android 10 and later, see [mobile/README.md](mobile/README.md). The whole panel, at home or through ZeroTier, with the fingerprint of the phone as a lock. "Open router page" opens access points and the routers of customers in a second window of the app.
- New: notifications in that app. Customers whose plan ended or who came into grace, a new unregistered device, a router that does not answer and a lost internet line. The phone looks about every 15 minutes, at home or with ZeroTier on.
- For the notifications the router gives the app a key after a sign-in. It reads counts and nothing else, for 180 days or until a new admin password. Without the app nothing changes: no browser asks for it.
- Records and settings do not change. Going back to 0.57.1 needs nothing, the app then shows the panel without notifications.

## Phase 12 · A connection that waited for nothing 0.57.1-r1
- While the customer page can appear, a phone that used a source port again within a minute for another address got its answer in the name of the earlier address. That one connection hung until the app gave up. Now each new connection to port 80 forgets the last use of its port. HTTPS was never concerned.
- Records and settings do not change. Going back to 0.57.0 needs nothing.

## Phase 12 · The bill grows with the days of grace 0.57.0-r1
- The customer page asks for the monthly fee and for each day of internet since the plan ended. A day costs a thirtieth of the fee, the sum is rounded to whole taka. Example: 500 taka a month and 57 days are 500 + 950 = 1,450. It counts from the day after the paid through date.
- The page shows the total, the monthly fee, the days with their price and the credit, which is taken off. {bill} in the texts is the total.
- Paying that total pays those days and one month from today. The Pay form shows "Due today", the month buttons include the days, and the review and the history name their price. The Overview shows the amount due.
- With less than the total nothing is renewed: the money waits as credit and is taken off the next bill. The review says how much is missing. Under "Calculate expiry", "Without overdue days" gives the days away, which is what "Automatic" did until 0.56.1, and "From previous expiry" goes on from the old date as before.
- Days without internet cost nothing: the count stops at the last day of grace, and on the day the owner blocks or expires a customer by hand.
- Payments, credits and dates that are saved already do not change, and neither does the form of the records. 0.56.1 runs on them and counts new payments in the old way.

## Phase 12 · A guest code in the plan 0.56.1-r1
- "Plan and access" of a customer that exists has the guest code too, as "Add customer" has it. It appears as soon as the monthly fee is 0, with a random code that can be typed over. In 0.56.0 it appeared only on the card, after the new fee was confirmed.
- For a customer who is free already, the code alone can be set, changed or removed there, without a change of the plan.
- Records do not change. Going back to 0.56.0 needs nothing.

## Phase 12 · Guest codes and a date for grace 0.56.0-r1
- New: a free customer can have a guest code of 4 to 6 letters or numbers. A device that is not registered sees "আপনি কি গেস্ট?" at the bottom of the customer page, enters the code and is registered for that customer by itself, up to the device limit. The question shows only while some free customer has a code.
- The owner types a code or takes a random one: with "Add customer" when the monthly fee is 0, and later on the card of the customer, with Copy, Change and Remove. Two customers never have the same code.
- After five wrong codes in ten minutes a device has to wait. All devices together have 60 wrong tries in ten minutes. A code does not work for a blocked customer or for one who pays now.
- New: the last day of grace can be picked as a date, beside the number of days. Each one follows the other. Days are what is saved, so they hold for the next months too.
- Whoever knows the code can use it until the device limit is reached. Removing or changing a code leaves the devices that joined.
- No new table: backups of earlier versions restore as before, and 0.55.1 runs on these records and ignores the codes.

## Phase 12 · The internet line and the sockets 0.55.1-r1
- The panel finds the internet line by itself: the device of the default route, PPPoE too. Before, "Internet device" on the LuCI page had to be chosen by hand. Without it the Overview said "WAN not set" and the graph of "Live bandwidth" stayed empty. A choice made there still wins. Automatic never takes the own network, the customer network or ZeroTier.
- A PPPoE line is named as such on the Overview. When the connection is lost, the last line found is shown as down.
- New on the Overview: "Network ports" with each LAN and WAN socket, 10 to 10000 Mbps, half duplex, "No cable" or "Switched off". It is the speed that both ends of the cable agreed on, not a speed test.
- Limits: an internet line with IPv6 only is not found by itself. With two internet lines the one that OpenWrt prefers is shown.
- Records do not change. Going back to 0.55.0 needs nothing.

## Phase 12 · The Ridge look and live speeds 0.55.0-r1
- The panel has the approved Ridge look: forest green with lime, the landscape with mountains, tower, river and sun, the router, flat colours without gradients, light and dark. Every page and function of 0.54.0 is still there, see [docs/RIDGE.md](docs/RIDGE.md) for the list. The panel stays entirely English.
- Live speeds, measured by this router: the internet line, every customer and every registered device, with average, peak and a graph. Customer speeds can be sorted by download, upload, both, name and online. When there is no measurement the panel says why and shows no number.
- System has "Monitoring settings": a reading every 1, 2, 3, 5, 10, 15, 30 or 60 seconds or an own number up to 300, 30 seconds to 60 minutes of graph, switches for live monitoring, customers, devices and small graphs, pause and defaults. The default is 3 seconds and 5 minutes. A change works at once. It is kept over restarts and upgrades. Data usage, bills, access and speed limits do not depend on it.
- Nobody watching costs nothing: without an open page no live counter is read. Several open pages share one reading. Samples stay in memory, never on the flash.
- Quick find with Ctrl+K or the search button: customers by name, number, phone and MAC address, devices and pages.
- New pages Portal preview, Router test and Firmware update. The last one compares a file with its SHA-256 in the browser and lists the steps. It installs nothing: LuCI does that.
- The Overview has the customers that need attention with their bill, router traffic by day, week, month and year, and clickable counters. Customer cards show the speed, today's data and how many devices are online.
- The Bengali customer pages have the approved look with the landscape. A customer whose internet works sees "ইন্টারনেট চালু আছে" with the own name instead of "কোনো নোটিশ নেই", and a blocked customer sees the own name too. What the pages do has not changed.
- An open Overview now notices by itself when another device signs in, because it asks for speeds.
- Limits: this router sees a customer's own router as one device. Traffic that does not pass this router, for example between two phones on one access point, has no speed here. Speeds are the average since the reading before.
- Records do not change. A new small file `monitor.conf` holds the settings. Going back to 0.54.0 needs nothing, that file then stays unused.

## Phase 12 · Addresses survive a restart of the router 0.54.0-r1
- After a restart, a power cut or a new firmware this router remembers which device has which address. Before, the list was empty each time. Devices behind an access point or a switch do not notice the restart and use their address for hours without asking, so another device could get the same one. Both then lose the internet again and again, although each shows a correct address.
- The list is saved within five minutes after a new device came, at a clean restart at once, and otherwise every three hours at most. After a power cut the devices of the last five minutes can be missing.
- After the restart each saved address stays with its device for at least twelve hours.
- The first start after installing 0.54.0 has no saved list yet. Switch the access points and customer routers off and on once after it, then every one of them asks anew.
- Not covered: an address typed in by hand from 10.66.0.20 to 10.66.0.249. Take 10.66.0.2 to 10.66.0.19 for those.
- The new start script is `kahaf-addresses`. It belongs to `main.ports` and does nothing when that is off. Records do not change. Going back to 0.53.0 needs nothing, the saved list then stays unused.

## Phase 12 · Access points stay quiet, and signing in without the password 0.53.0-r1
- This router now offers an address at once. Before, it first looked for three seconds if a new address was free and answered nobody meanwhile, longer when several new phones came together. Some access points, for example of TP-Link, turn on an address server of their own when they hear no answer, and phones behind them then lose the internet. The setting is `noping` under DHCP. It is set only if this router gives out the addresses of the customer network and the owner has not set it either way.
- Nothing has to be changed on the access points. A cable from LAN of this router to the WAN socket of an access point in access point mode is right, and so is LAN to LAN with its DHCP server off.
- Not proven: how long a TP-Link Archer C64 waits before it turns its server on. The test uses a stand-in that waits one second. After a power cut an access point can still start before this router and give out wrong addresses until it hears the first answer.
- Without the look, an address that somebody typed into a device by hand can be offered to another device. The other device notices that and asks again. Take 10.66.0.2 to 10.66.0.19 for addresses by hand, which this router never gives out.
- "Stay signed in on this device" on the sign-in page of the panel, not ticked by default. The device then opens the panel without the password until 30 days after its last use, also after a restart of the browser, the phone or the router. "Sign out" ends it on that device. A new admin password ends it on every device.
- The address at home and the ZeroTier address are two pages for the browser, so each needs the tick once. As before there is one session at a time.
- Whoever holds the unlocked phone can open the panel. If it is lost, change the admin password.
- Records do not change. Going back to 0.52.0 needs nothing, `noping` then stays and does no harm.

## Phase 12 · New look of the customer pages 0.52.0-r1
- All pages that customers see have one new look with smaller text: a header with the network name, the bill as a table with names on the left and values on the right, buttons of one size, and one clear main button. The texts and what the pages do stay as they are, also the MAC address box and the countdown, which now runs along the line under the header.
- "বুঝেছি" is now the last button, below the payment information and the phone number.
- "Developed by" with a link to devtanvirul.com stands at the end of every customer page, of the panel and of the Kahaf OS page in LuCI. While a customer has no internet the link cannot open, because only this router answers then.
- The previews in the panel follow the new look. "Portal preview" needs fewer requests than before, which helps over a slow link.
- Records and settings do not change. Going back to 0.51.0 needs nothing.

## Phase 12 · Customer names on the Devices page 0.51.0-r1
- Devices that are registered show the name that the owner saved for the customer as their heading. Before, they were called "Unnamed device" when the device itself sent no name, as routers often do. The name that the device sends, if there is one, stands below as "Device name". The button with the KH number stays.
- A customer without a name shows the name of the device, or else the KH number. Devices that are not registered are shown as before.
- The search on this page finds every customer by name. Before, only customers whose card was open already on the Customers page.
- "Check connection" shows the same name.
- Records and settings do not change. Going back to 0.50.0 needs nothing.

## Phase 12 · Other routers cannot hand out addresses any more 0.50.0-r1
- When a router or access point on the customer network gives out addresses of its own, devices got for example 192.168.0.x instead of 10.66.0.x and had no internet. Which of the two answered first was chance, so one band worked and the other did not. This router now stops such answers at the socket or Wi-Fi they come from. It also stops foreign IPv6 router messages and devices that claim to be 10.66.0.1.
- This router now always gives out its addresses. OpenWrt stays silent on a network if another address server answers while it starts, and then nobody gets a right address until the next restart. The customer network gets the setting "Force" under DHCP for that. A pool that the owner switched off stays off.
- Overview and Devices show a warning while it happens and for 24 hours after: the address, MAC address and socket or Wi-Fi of the other router, and what to change there.
- LAN sockets of the customer network no longer reach each other directly, only this router, the internet and the Wi-Fi. Otherwise the switch would pass the wrong answers on by itself. Access point chains, customer routers, the notice page and the reminder work as before.
- Limit: devices that are connected to the other router itself, or to a switch or access point together with it, still get its addresses, because that traffic never comes here. Its DHCP server has to be turned off there.
- A device that already has a wrong address gets the right one when its Wi-Fi is turned off and on.
- On after the update without a setting. To turn it off: `main.ports` 0. Records do not change.

## Phase 12 · Reminder on every phone in the grace period 0.49.0-r1
- In the grace period the page now also opens on phones behind the router of a customer, each time a phone joins its Wi-Fi, as the page for an expired plan does. The customer's router needs no setting. Before, it came only after that router was restarted.
- Behind access points (LAN to LAN) it came already, now also tested with two in a row. Wi-Fi switched off and on counts as a new connection after 5 seconds instead of 15.
- The internet and the apps go on for everybody. Only plain web requests make one extra step inside the router, HTTPS is never touched.
- Limits: phones behind one router share its address. A phone that joins within 30 seconds after another one closed the page, or about 10 minutes after one ignored it, may miss it that time. See docs/REMINDER.md.
- Records and settings do not change. Going back to 0.48.0 needs nothing.

## Phase 12 · Customer routers from outside 0.48.0-r1
- Panel, Network page: "Customer routers from outside", off by default. While it is on, devices in the owner's ZeroTier network reach the sign-in pages of customer routers (TCP 80, 443, 8080 and 8443), and nothing else there. SSH, the owner's network and the internet stay closed for that way, and customers get no way back.
- The page then shows the one route to enter once at ZeroTier, under Managed Routes. Without that route a phone does not know the way.
- Panel, Devices page: "Open router page" beside every device that is there. It opens http:// and the address of the device in a new tab, at home and from outside. Phones have no such page.
- It works also while the customer's plan is over, and does not count as the customer's usage. The router has to allow Remote Management from 10.66.0.1.
- Turning on also ticks IPv4 Masquerading of the customers' firewall zone. Turning off removes the rule and leaves that tick.
- LuCI, Kahaf OS, line 5: "Turn off" and a change to another ZeroTier network close this way too.
- Going back to 0.47.1 or older: turn it off first, or delete the rule Kahaf-Customers-ZeroTier under Network, Firewall, Traffic Rules.

## Phase 12 · Customer routers open from the owner's network 0.47.1-r1
- LuCI, Kahaf OS, "Create customer network" now also lets the owner's own network open devices on the customer network. Type the 10.66.0.x address of a customer router in the browser, for example http://10.66.0.21. Customers still reach neither the owner's network, LuCI nor the panel.
- Customer routers see this router (10.66.0.1) as the visitor. So a TP-Link can allow this one address under Security, Remote Management, and its page opens for the owner even while the plan is over. This traffic does not count as the customer's usage.
- Only networks made from now on get this. An update changes no firewall setting of an existing network: there, under Network, Firewall, allow lan to forward to kcustomer and tick IPv4 Masquerading for kcustomer.
- Not through ZeroTier. If the owner's firewall zone is not clear, nothing is opened.

## Phase 12 · Old routers, 5 GHz in Bangladesh, personal Wi-Fi 0.47.0-r1
- A phone behind an old router now reaches the notice page by itself. Such routers often ask a name server of their own, for example 8.8.8.8. After the plan ended these questions were dropped, so the connection check of the phone never started. While a device has no internet, this router now answers them itself, in the name of that server. Devices with internet keep their own name server.
- The notice also appears for a router with an address set by hand, and after a restart of this router, when the list of addresses is still empty. The device is known by its hardware address on this very connection. An address that is leased to another device still shows nothing.
- Unusual connection checks of old devices are led to the page too, instead of an error.
- Network, Radios: 5 GHz has a button "Use a channel for Bangladesh". It sets the country BD on all radios together with channel 149, because one does not work without the other. Some phones in Bangladesh do not show 5 GHz on channels 36 to 48. The editor now offers only channels that the country allows.
- Network, Personal Wi-Fi: lists the owner's own Wi-Fi, changes its name and password, and "Add personal Wi-Fi" makes a new one per band. No plan, no limit, never open. The two minutes to confirm apply here as well.
- LuCI, Kahaf OS, line 7: "Turn off" also removes a key that a power cut left half made.
- A phone that is connected while the plan ends may show the page only after its Wi-Fi was off and on. HTTPS pages cannot be led anywhere, a phone waits for its connection check.
- Going back to 0.46.0 or older: personal networks, country and channel stay as they are. Change them in LuCI, Network, Wireless then.

## Phase 12 · No more browser warnings 0.46.0-r1
- LuCI, Services, Kahaf OS has a line 7, "Browser warnings". "Stop the warnings" makes a certificate authority on the router. The owner installs its file once on each of their own devices, and Chrome, Edge and Safari open the panel at home, the panel from outside and LuCI from outside without a warning. Off until the owner presses it.
- The file can vouch for the addresses of this router only. Whoever steals its key cannot imitate any other site with it.
- The automatic renewal signs with it, so the devices notice nothing. The file itself lasts 20 years.
- Line 7 has the link to the file, the steps for Android, iPhone and Windows, and its fingerprint. It says so when an address is not covered, then a new file is needed. "Turn off" deletes the key and goes back to certificates that sign themselves.
- The first time every browser asks once more, until its device has the file. Android shows afterwards that the network may be monitored. That means this file.
- Going back to 0.45.0 or older: the certificates stay valid until their next renewal, the warnings come back then. Turn line 7 off first, so that no key is left behind.

## Phase 12 · Payment reminder in the grace period 0.45.0-r1
- During the grace period the notice page opens by itself each time the customer joins the Wi-Fi, through the sign-in window of the phone. The internet keeps working meanwhile. It needs "Customer page" and "Access by plan" switched on, and ends with the payment or with the grace period.
- The page counts down and goes away after 10 seconds, or with "বুঝেছি". Then the connection check of the phone succeeds, so the phone can close its window. If it stays open, it says "ইন্টারনেট চালু আছে, এই পাতাটি বন্ধ করতে পারেন।". The payment details open on a page without a countdown.
- New placeholders: {days} since the due date, {left} until the internet stops, both in Bengali digits, and {due} for the due date. {name}, {bill} and {date} work as before. In the grace period {date} is the last day with internet, not the due date, so the new standard message uses {due}. The words fit the last day and a grace period without an end.
- Billing, Billing portal: a part of its own for the grace period, for an expired plan and for a new device, buttons that write a placeholder at the cursor, "Close after" from 5 to 60 seconds, a preview of all three pages as on a phone, "Save", and "Reset to default" with a confirmation.
- Own texts stay as they are. The standard message of the grace period, if nobody changed it, becomes the new one.
- Going back to 0.44.0 or older: own texts then show {days}, {left} and {due} as they are written. With a "Close after" other than 10 those versions cannot read the row and show "try again later" instead of notices, so set it to 10 and save first. Records keep their format, and backups fit both ways apart from that.

## Phase 12 · Certificates that renew themselves 0.44.0-r1
- The router renews the certificates of the panel by itself, 45 days before they end: at home, through ZeroTier, and for LuCI from outside. Nobody has to press "Renew certificate" any more, the button stays.
- New certificates last 820 days instead of 90. A certificate from an older version stays until 45 days before its end and is then replaced by a long one.
- It happens only with a clock that has the time from the internet. A power cut at any moment leaves a complete certificate. If a renewal fails, the old one stays and the router tries again every hour.
- LuCI, Services, Kahaf OS shows the end and the last automatic renewal, and a warning only after a failed one. The Overview of the panel warns only when less than 30 days are left.
- After a renewal the browser asks about the panel once more, as after the button. See openwrt/HTTPS.md for what browsers accept.

## Phase 12 · LuCI from outside 0.43.0-r1
- LuCI, Services, Kahaf OS has a new line 6 "OpenWrt (LuCI) from outside". It opens LuCI through the owner's own ZeroTier network, over HTTPS on port 8444. Off by default, switched on after a confirmation, switched off with one button.
- It needs the panel from outside (line 5) and a router password. Turning line 5 off, or entering another ZeroTier network, closes it too. The switch survives a restart.
- Nothing opens on the internet side or for customers, and SSH stays closed.
- Before going back to 0.42.0, switch line 6 off. Otherwise a firewall rule for port 8444 stays in the ZeroTier zone, with nothing behind it.

## Phase 12 · MAC address on the portal 0.42.0-r1
- The page for a device that is not registered, and the one of a blocked customer, show the MAC address of that device with a badge "Private MAC" or "Device MAC", so that a customer can read it out on the phone. Private means what it means on the Devices page: the phone made the address up for this network.
- The address is the one the kernel and the DHCP lease agree on for this connection. Nothing in the request can change it. If the router cannot confirm it, the older page without an address appears.

## Phase 12 · Page for a new device 0.41.0-r1
- A phone that is not registered yet sees "আপনার ইন্টারনেট এখনও সচল হয়নি" with a red icon, how to get in touch, the support phone and a call button. Before, it said that there is nothing to show.
- Title and message of that page are edited under Billing, Billing portal, the number there is "Support phone".
- A blocked customer sees the same design with the words of v7.3, "সংযোগ বন্ধ আছে", and still no bill.
- The open page asks again every minute, so it changes by itself after a registration.
- A phone whose address the router cannot confirm, for example after a restart, is still told to switch its Wi-Fi off and on.
- Records keep their format. Own texts for new devices are stored in the row of the portal texts. Before going back to 0.40.0, set both to the standard texts, because 0.40.0 cannot read the row otherwise and shows "try again later" instead of notices.

## Phase 12 · Second check of everything 0.40.0-r1
- A full storage no longer stops the panel. Before, a payment or a saved customer ended the record program, and after four times the router left it off until the next restart. Now the panel refuses the change, says that the storage is full and points to the Database page. Reading, deleting and signing in go on.
- A program that ends is started again, unless it fails five times in quick succession. Before, three failures within an hour were enough to leave it off.
- The Devices page asks the router 12 times instead of 86 for 455 devices, and shows 60 at a time. The Overview needs 28 requests instead of 36. This counts most over ZeroTier.
- Eight connections at a time instead of four, so spare connections of a browser do not make a second device wait.
- "Add customer" can go on to the speed limits and priority of the new customer.
- Amounts have thousands separators, large usage is shown in TB, MAC addresses stay on one line, fields in dialogs have one width, the Database page and the payment form are tidier on a phone, and the note about internet access is shorter while all is well.

## Phase 12 · Database page and image 0.39.0-r1
- Every backup on the router can be deleted, one by one or all together, each after a second click. Saving time and place must match, so a newer copy is never deleted by mistake.
- New page "Database": used and free storage, number and size of the backups, and every way to clear records in one place: backups, receipts, data usage with its time limit, customers.
- The sign-in page is closer to v7.3.
- A first image for the Cudy WR3000S V1, only on request and not written to a router yet, see docs/IMAGE.md.

## Phase 11 · Sign-in over a slow link 0.38.2-r1
- The panel opens over a slow mobile link. Its files go out compressed to browsers that accept it, 69 KB instead of 259 KB for the largest, with their length, and may take up to 90 seconds as long as they move. Before, the connection ended after 12 seconds, and "Sign in" then did nothing.
- "Sign in" works only once the page is complete. If a part does not arrive, the page says so.
- "Add customer" has a field for the first device, as in v7.3. The device keeps its own review and confirmation after the customer.
- In the list of customers for "Approve" and "Collect bill" the first row no longer has the colour of the main button, which hid its text.

## Phase 11 · Buttons of the panel from outside 0.38.1-r1
- LuCI, Services, Kahaf OS, line 5 shows its buttons. In 0.38.0 it said "[object HTMLButtonElement]" from the step "Connect" on, so ZeroTier could not be switched on.

## Phase 11 · Panel from outside 0.38.0-r1
- The owner can reach the panel through their own ZeroTier network, set up in LuCI under Services, Kahaf OS, line 5. Off by default. Only the panel is reachable there, with a certificate of its own. See docs/REMOTE-ACCESS.md.
- The LuCI page tells the two listeners apart, so "Running at" speaks only of the panel in the owner's network.

## Phase 10 · Staying signed in, shorter passwords 0.37.0-r1
- A reload of the page keeps the sign-in of that tab. The tab stores its CSRF value and the end time in sessionStorage. The session cookie stays out of reach of scripts, and neither opens anything without the other. A new tab asks for the password.
- A session lasts while the panel is used, up to 12 hours, instead of 15 minutes in every case. Without a key or a touch the page signs out after 30 minutes. The router ends a session after an hour without a request of the owner. Status refreshes of the page do not count.
- The owner password needs 6 characters instead of 12. After five wrong passwords the pause is one minute, and every further five double it, up to 16 minutes.
- The passphrase of a downloaded backup keeps its 12 characters, because the file leaves the router.

## Phase 10 · Where to switch the pages on 0.36.2-r1
- When the System or Network page is switched off, the panel names the place in LuCI: Services, Kahaf OS, "What runs". Text only.

## Phase 10 · Unsaved changes in LuCI 0.36.1-r1
- The panel sees unsaved changes of an open LuCI session and makes no change to the same configuration until they are saved, discarded or the session ends. Before, a later Save & Apply in LuCI could take the panel's change back.

## Phase 10 · Collect a bill and approve a device 0.36.0-r1
- Billing has "Collect bill": customers whose bill is due stand first, others are found by name, number, phone or MAC. A choice opens the payment form of that customer. Customer cards have "Pay" for the same form.
- When the router refuses a payment before anything is written, the panel says so and the owner stays signed in. An unclear outcome still signs out.
- Devices has a search box for name, customer, MAC and IP. "Approve" on an unregistered device leads to a customer, or to a new one, and fills in the address. Nothing is saved without the usual confirmation.
- The MAC field puts the colons in by itself. The search KH-1 also finds KH-001.
- Records, settings and access rules are unchanged.

## Phase 11 · Findings of four reviews 0.35.0-r1
Package:
- Installing a newer package over a running one now restarts the programs. Before, the old programs kept running until the router restarted. The step to 0.35.0 itself still needs one restart, because the old service files start it.
- The panel waits for its networks instead of giving up, and follows them when a network restart creates the bridge again.
- The LuCI page says "Running at" only while the router has that address. It reads the settings again before it creates or changes the customer network, so an old browser tab cannot put a customer socket back into the private network.

Customer page and rules:
- The join probe of iPhones (HTTP/1.0) now leads to the notice page. The open page shows a payment by itself within a minute. Unused connections of a phone make room for new ones. A customer without a lease is told to switch the Wi-Fi off and on once.
- With a shared line the router's own and the private traffic no longer wait in a queue of three packets on PPPoE.
- A blocked device can no longer send with a priority tag (VLAN ID 0). A registered device still can.

Panel:
- After a deletion the message leads to the backups, the menu has Backups, and the review says when a customer comes back.
- The sign-in page says why a session ended and that a password was wrong. An old tab no longer signs out a newer one.
- Fields take Bengali digits, spaces and thousands commas, and the message names the wrong field. The search finds a phone number however it is written.
- A new customer is shown at once, the Overview is current after a change, and cancelling the file picker no longer closes Backups.

## Phase 11 · Why the panel does not run 0.34.3-r1
- When all four steps on the LuCI page are done and the panel still does not run, the page says so and leads to the system log, where the reason stands. Before, it only repeated that the steps must be done.

## Phase 11 · The link from LuCI to the panel 0.34.2-r1
- The link "Running at" on the LuCI page opened an error, "HTTP ERROR 400", instead of the panel. Chrome marks a step from LuCI to the panel as a visit from another site, and the panel with billing refused all of those. The page itself now opens from a link. Everything else, such as files, frames and all actions, is still refused from outside.

## Phase 11 · Start after a restored router backup 0.34.1-r1
- After a router reset, a restored LuCI backup and a new installation the panel did not start. An OpenWrt backup holds files but no folders, so the restore created the private folders for root and both programs stopped at once. The service now gives these folders back to its own account before it starts, and says so in the system log. No record is changed.
- When the panel or its records program cannot start, the system log now says why, in one fixed sentence without any private value.
- Links and files with a second name are not touched. Only the start of the service does this, LuCI has no call for it.

## Phase 10 · Today on the Overview 0.34.0-r1
- The Overview of the billing panel shows how many devices are online now and how many are not registered. A tap opens the Devices page with that filter, which has "Online now" as a new choice.
- When data usage is collected, the Overview also shows today's data with its chart, a link to it in the router card, and the five customers who used most today.
- These figures are read when the page opens and on Refresh, not by the timer. An open page still signs out after the usual time.

## Phase 10 · One payment form 0.33.1-r1
- Billing history has one form for a payment, with a visible name on every field and the month buttons first. The separate "Preview payment" calculator is gone from the packaged panel, because Review payment shows the same result before anything is saved.
- Data usage shows gigabytes first and the exact bytes in small print below. The period fields and buttons are aligned, and "3 periods ago" is no longer cut off.
- The note about data usage names the System page instead of an option of the configuration file.

## Phase 10 · The panel in the approved design 0.33.0-r1
- The panel now has the look of the approved v7.3 reference: side menu with groups and icons, a bottom bar on phones, a dark router card, coloured account cards, and the same colours in light and dark. All values still come from the router, no example data is included.
- New page Billing with the month's collection, due accounts, credit and receipts. Billing portal and Backups moved there from the Customers page. Payment history no longer has a button, the page opens it.
- A customer card shows the initial, number, phone and state at a glance. Devices, Billing history and Data usage stay in sight. Edit profile, Plan and access, Speed limits, Add device, Portal preview and Delete customer are behind Manage.
- Overview: new count Needs attention (grace and expired). The health lines are filled, coloured by state, and name the reading under the finger or pointer.
- The theme is chosen with three buttons. A saved choice is kept.
- Messages such as "Payment saved" stay on the screen while you scroll and disappear with a tap or on the next page.
- Records, settings and requests to the router are unchanged.

## Phase 5 · Internet side not offered in the setup 0.32.2-r1
- The setup page in LuCI no longer offers the internet connection as your own network or as the customer network. Behind another router it has a private address and stood first in the list, seen in the first test on a real router. The firewall already kept the panel closed there.

## Phase 9 · Short request on the customer page 0.32.1-r1
- Fixed: a very short request line, sent for another site, made the customer page look at up to four bytes in front of its own input. It only compared them, so it could not show or change anything. Found by feeding random requests to the parser.

## Phase 10 · Search in all customers 0.32.0-r1
- The customer search and the state filter of the billing panel now look at all accounts on the router and show the matches while you type: name, customer number, phone, a MAC address or a part of it, or a state. Before, the browser read every customer one by one, and each press of the search button went only 36 records further.
- Matches come in parts of 25. Bengali letters that can be written in two ways are found in both.
- Cards stay in the order of their customer number, also when a search has shown a later one first.

## Phase 9 · Larger customer networks 0.31.0-r1
- Usage is counted for up to 1,024 registered devices instead of 256. Devices above the limit still work, but have no usage. Reading 1,024 devices took 0.07 seconds in a test with the real nftables on a build machine.
- Fixed: in a customer network with more than 254 addresses, the customer page treated every device outside the router's own block of 256 as unknown.

## Phase 10 · VLAN of the provider 0.30.0-r1
- The Network page can set the VLAN number that some providers require, from 1 to 4094, for DHCP, PPPoE and fixed addresses. Every interface on the same port moves along, IPv6 for example. The same two minutes to confirm apply.
- A number is refused when the result is the customer or the management device, or a name too long for the kernel.

## Phase 5 · Change customer sockets 0.29.0-r1
- The LuCI page can move sockets between your own and the customer network later, in both directions, with the same way back after 90 seconds. One socket always stays yours, and a customer network without Wi-Fi keeps at least one.

## Phase 9 · Records survive an OpenWrt upgrade 0.28.0-r1
- Fixed: an OpenWrt upgrade that keeps settings would have deleted all customers, payments, backups, the owner account and the certificate. OpenWrt only keeps listed files, and /etc/kahaf was not on the list. Now it is, and the list keeps itself, so records also survive a second upgrade before the package is installed again.
- For the same reason these files are now inside the backup that LuCI makes under System → Backup. Treat that file like the customer records themselves.

## Phase 10 · MAC address for the provider 0.27.0-r1
- The Network page can set the MAC address that the internet provider sees. Some providers only accept one known device, for example the old router. The page shows the address in use.
- Leaving the field empty brings back the router's own address, also when one was already set in OpenWrt before. The same two minutes to confirm apply.
- Addresses of groups and all zeros are refused.

## Phase 5 · Customer network from LuCI 0.26.0-r1
- "Create customer network" on the LuCI page makes the separate network that customers need: the sockets you tick and, if you like, a customer Wi-Fi with a password. Before, this had to be put together by hand from four LuCI pages.
- Customers there get an address, names, the customer page and the internet. They cannot reach your network, LuCI or the panel. The address range is a free one.
- Only new sections are written. The ticked sockets leave their old bridge, one socket always stays, and nothing else changes. A radio that is off stays off, because an open network could be on it.
- LuCI applies it and goes back by itself after 90 seconds if the browser cannot reach the router any more. Routers with bridge VLANs or without a zone named wan are refused with a reason.

## Phase 10 · Connection check 0.25.0-r1
- "Check connection" on the Devices page says why one device has no internet. It follows the way from the internet to the account: does a server outside answer the router, does the router see the device, has it an address that nobody else uses, is it registered and is its plan open. The first fault is named.
- Everything shown is measured or read at that moment. The approved design only simulated this screen. The page says what the router cannot see: the device's own settings, faults behind another router, and page speed.
- An expired or unregistered device is only called a fault while access is really enforced.
- The internet check asks the router's own DNS service for a random name below example.com, which proves a fresh answer from outside. It runs only when the owner presses the button, and waits 1.5 seconds at most.

## Phase 10 · Cable or Wi-Fi, and a certificate reminder 0.24.0-r1
- The Devices page shows for each device whether it is on cable or Wi-Fi and on which port or access point, and can list only one kind. It comes from the bridge table of the kernel, read without root. A device behind a separate access point counts as cable. A device the bridge does not know shows nothing.
- The Overview shows until when the panel certificate is valid. From 14 days before the end it says so at the top, and where to renew it.

## Phase 5 · First setup from LuCI 0.23.0-r1
- New LuCI page "Services → Kahaf OS": choose your own and the customer network, create the panel certificate, set the owner password, switch each part on. Nothing needs a terminal any more. Everything is still off after installation.
- The password is chosen on the panel's own HTTPS page, never in LuCI. LuCI shows a random code that works once within five minutes and five tries, and the certificate's SHA-256 fingerprint to compare with the browser's warning.
- The same page resets a forgotten owner password. Customers and payments stay. It also renews the certificate, which ends after 90 days, and shows when.
- Behind it is one small root helper (setup/main.c) that LuCI's rpcd starts per call, only for a signed-in LuCI user with the `kahaf-setup` access group. It takes no value from the page. The certificate, the listener and the password writer run as the `kahaf` account.
- The page where the owner chooses the password is now in English, like the rest of the administration.

## Phase 9 · Usage by the time of day 0.22.0-r1
- The daily chart shows measured download and upload in two-hour parts, for all customers on the Usage page and for one customer in the report. The approved design only showed an estimate there. Here a part without counting is marked as missing and nothing is estimated.
- The router keeps the parts for eight days, in a small store of its own (`hours.db`). Totals still come from the daily records and do not depend on it. It is written about once in half an hour, to spare the flash.
- Deleting usage by date also deletes the parts of those days, in the same transaction.

## Phase 10 · Guest Wi-Fi 0.21.0-r1
- The Network page sets up one Wi-Fi for visitors, on both bands. Guests reach the internet, but not the router's pages, the personal network or the customers. They are not billed. A password is required.
- It has its own subnet (from 10.77.0.0/16, checked against the networks and routes of the router), firewall zone and address pool. Nothing that exists is changed, and settings of somebody else under the same names are left alone.
- The way back now covers several files. Network, firewall, addresses and Wi-Fi change together, and return together without an answer, after a crash or a power cut. Never a mix.
- Still behind `main.network`, default off.

## Phase 9 · Fair sharing of the internet line 0.20.0-r1
- The owner can set the speed that all customers share. When the line is full, every customer gets an equal part, however many connections each one opens. The saved priority now works: High goes first, Low last, and everybody keeps a small guaranteed part.
- Off by default. It needs access enforcement and two packages that are not dependencies: `kmod-sched-core` and `tc-tiny`. The panel says when they are missing.
- The queues are separate from the access rules. If they fail, blocks and speed limits stay in place and traffic flows as before. Personal and management traffic is not limited. A queue of another program, such as SQM, is never replaced.
- The System page saves the speed. The access status shows whether sharing really works.

## Phase 10 · Wi-Fi radios and separated devices 0.19.0-r1
- The Network page changes channel, mode, width and power of the radios that carry a customer Wi-Fi. It offers only channels without a radar wait and shows the country, because the country decides what is allowed. A present value that the page does not offer stays unless the owner picks another.
- Devices on one customer Wi-Fi can be kept apart from each other.
- Both use the same way back as the other network settings: without an answer the earlier ones return after two minutes. The editor says when the owner's own Wi-Fi shares the radio.
- Fixed: the editors on the Network page and the restart plan had a large empty space above their fields.

## Phase 10 · Notice page opens by itself 0.18.0-r1
- With the notice page and access enforcement both on, plain web requests of blocked devices are answered by the notice page. That is how phones notice it and offer to open it. Encrypted pages just fail to load, as before.
- The rewrite is part of the enforcement table and happens before routing. Nothing else opens for blocked devices, no NAT or firewall rule is added, and these packets are not counted as usage.
- The portal answers a request for another site with the address of the notice page only. Before, it answered 400.

## Phase 10 · Router health and usage of all customers 0.17.0-r1
- The new Usage page shows the counted data of all customers together per day, week, month or year, and each customer's share, highest first. Records of deleted customers are named as such.
- The Overview shows memory, record storage, internet and customer network speed as lines of up to the last 30 minutes, from the same readings as before. No extra requests.
- The lines exist only in the open page. They start empty at each sign-in, and a missing reading leaves a break instead of a zero.

## Phase 10 · Last seen 0.16.0-r1
- The Devices page also lists registered devices that are not on the network now, with the time since the router last reached them and the last day with counted data.
- The time is kept in memory only, so nothing is written to flash. After a restart it is unknown until the device returns.

## Phase 11 · Kahaf and plain OpenWrt mode 0.15.0-r1
- The System page can switch to plain OpenWrt mode and back. Plain mode pauses access rules, speed limits and the notice page together. Accounts, payments, usage and every switch stay saved.
- Going back shows how many devices on the network are not registered.

## Phase 9 · Delete data usage by date 0.14.0-r1
- The System page can delete daily usage up to a chosen date, for one customer or all. The review shows days, customers and totals first. It works while the collector runs.
- Usage is in no backup, so this is final, and the page says so. The last two days, customers, devices and payments stay.

## Phase 10 · Internet connection from the browser 0.13.0-r1
- The Network page can switch the internet interface between DHCP, PPPoE and a fixed IPv4 address, with optional DNS servers. It shows whether the interface has an address now.
- Off until `main.uplink` names the interface. An interface on the customer or management device is refused.
- The earlier settings return unless the owner confirms within two minutes, also after a failure, a crash or a power cut. The saved PPPoE password never reaches the browser.
- A fixed address that overlaps another network of the router is refused.

## Phase 10 · Portal preview per customer 0.12.0-r1
- "Portal preview" on a customer card shows the page that this customer gets today, made by the same functions as the portal itself. Active, blocked and unregistered customers get a short explanation instead. It reads only and never marks a notice as seen.
- The owner can limit how long data usage history stays, from 3 months to 10 years. The default keeps everything. The System page explains the deletion first. The collector then removes whole old months, away from midnight.
- Up to 50 customers can be selected and deleted in one step. The review names every one of them and adds up what is lost. One backup is saved first, and either all of the accounts close or none.

## Phase 10 · Customer addresses and planned restarts from the browser 0.11.0-r1
- The System page restarts the router daily or weekly at a Dhaka time, or on request after a review. Off by default. The plan waits for a set clock, runs once, skips a router that started less than an hour ago and lets a pending network change finish first.
- The Network page also changes the DHCP range, the lease time and whether addresses are handed out on the customer interface. Ranges that do not fit the subnet are refused. The old settings return after two minutes without confirmation, as for Wi-Fi. The router address and all other pools stay untouched.

## Phase 10 · Service control from the browser 0.10.0-r1
- System page behind `main.control`, default off. It turns traffic collection, the customer notice page and access enforcement on or off, each after a review. Before enforcement starts, the review counts the devices on the network that would lose internet.
- A small root helper makes the change. It accepts only the panel's service account and only those three options. It refuses when other `kahaf` settings are uncommitted, when the value changed since the page was read, or when the configuration is incomplete.
- Network page behind `main.network`, default off. It changes name, security, password and state of the Wi-Fi networks that belong to the customer interface alone. The old settings are kept on flash and return after two minutes without confirmation, also after a crash or a power cut. Passwords are never shown.

## Phase 10 · Access enforcement, record deletion and themes 0.9.0-r1
- Optional internet access enforcement by plan, block and expiry behind `main.policy`, default off. One nftables table on the customer interface lets registered devices in good standing pass and cuts existing connections in both directions. The panel shows the real state.
- Download and upload limits per customer behind the same option, shared by all devices of the customer. Saved priority is not enforced yet.
- Reviewed deletion of receipts and of single customers. Each deletion saves a verified backup first. Deleting a receipt never changes balance, dates or access, unlike a reversal.
- Light, dark and system themes in both packaged panels.
- Devices page in the billing panel: what the router sees on the customer network now, which devices are not registered, and a picker that fills the MAC address when a device is added. It reads the kernel neighbour table and the DHCP leases and stores nothing.
The collector no longer counts VLAN-tagged frames that belong to another interface.

## Phase 10 · Overview, traffic, portal and off-router backups 0.8.0-r1
Four parts of the product move from the lab or the emulator into the installable package. Every new service defaults to off.
- Overview screen with router health, link state and account totals in both packaged panels. Unknown values show as unavailable.
- Per-device traffic collection behind `main.traffic`, with the usage reports in the billing panel. Missing periods show as missing or incomplete.
- Bengali customer portal behind `main.portal`, on the customer interface only.
- Passphrase-protected download of a billing backup, and import as a separate copy that needs the normal review and restore.
- The writer refuses new records until a time service has set the router clock.
Restores and portal acknowledgments now share a lock, because an outside write during a restore could replay an old journal into the restored records. A failed backup or an early-clock quote no longer signs the owner out. One clock rule serves all programs: BusyBox ntpd leaves the kernel flag STA_UNSYNC set on a healthy router, so that flag alone would have stopped traffic recording for good.

## Phase 11 · Rotating billing backups
The packaged billing writer keeps the three newest verified backups and can restore one after an impact review. A restore first keeps the replaced records in a separate copy, which can be restored the same way. It ends the session and voids pending approvals. Interrupted work is finished or dropped when the writer starts. The lab writer keeps its single backup and separate candidate.

## Phase 10 · Packaged billing writer 0.7.0-r1
The installable package can now create customers, bind devices, change plans and record, correct or reverse payments in the real billing store. New programs `billing` and `httpsd-billing` replace the read-only pair when `kahaf.main.billing` is 1. It defaults to 0 and needs both existing gates. Shared codecs moved from lab macro names to PANEL_REPORTS and PANEL_PAYMENTS. Lab listeners, fixed lab addresses and the single-slot backup are compiled out. The panel states that it does not change internet access, speeds or serve the customer portal yet.

## Phase 11 · Isolated verification results
The authenticated English mode panel now drives both the supervised guest test and separate Linux queue and portal test. Check the pinned stock reference offline, reject mismatches, discard a temporary private data mount and verify disabled remote access. Production services, target partitions and the emulator are unchanged by these lab controls.

## Phase 11 · Independent management origins
Wire the native English mode panel to procd in a disposable ARM64 guest. Use distinct TLS credentials, cookie names, IP addresses and service users for reports and policy. Reject old mode credentials across expiry. Require an independent billing session during both authenticated transitions. Keep the existing production listener unchanged.

## Phase 11 · Timed guest expiry
The isolated lease test waits for an actual two-minute lease to expire with dnsmasq alive. Check a hold, rejected changes and a third acquisition without restarting the lease source.

## Phase 11 · New lease generation
Require a new acquisition from an empty lease file, distinct dnsmasq and worker PIDs, a later expiry, a sixth IPv6 challenge and authenticated reconciliation without changing the committed selection.

## Phase 11 · Lease producer outage
Terminate only the isolated guest dnsmasq process, verify the unexpired lease remains on disk and require mode changes to fail closed with the committed store intact.

## Phase 11 · Guest binding observations
Use dnsmasq lease identity, client-side address checks and per-release IPv6 reachability and MAC checks. Owner confirmed English admin controls and a Bengali customer portal.

## Phase 11 · Independent management continuity
Keep an authenticated usage cursor through a mode worker interruption. Recheck billing and directory reads on that session after recovery. Require explicit logout and retain existing report crash checks.

## Phase 11 · Scoped binding checks at guest release
Require a fresh challenge for every supervised test driver release including rollback and restart. Verify expired and conflicting records cannot clear the hold.

## Phase 11 · Shared bridge recovery
Kill the controller with one queue installed. Keep portal and forwarding held across restart and a missing IPv6 pair. Rebuild both trees after fresh challenges and recheck measured caps.

## Phase 11 · Supervised mode lifecycle
Exercise the private worker on a dedicated guest UID with independent forwarding denial, interruption, retained mode, fresh login and supervised stop.

## Phase 11 · Private mode worker
Add a private Unix socket API with login, read, guarded change and logout. Reconcile before serving. Refuse stale credentials and replaced or exposed state. Test interruption, rollback, restart and lost privacy during install.

## Phase 11 · Mode state across guest restarts
Add two machine cuts on the private ext4 disk. Recover the original mode before commit and the new mode after commit. Require the original verifier, a new session, stale refusal and a guarded switch back.

## Phase 11 · Authenticated mode controller
Persist the selected mode and revision in a separate private SQLite store. Require session and CSRF authorization and reconcile interrupted transitions behind a customer guard. Connect the controller to real queue rollback and portal gates in the disposable lab only.

## Phase 11 · Shared TCP and portal transitions
Test shared dual-stack TCP during rate suspension and transfer. Keep the portal listener alive behind a closed gate through incomplete restoration. Recheck withdrawn IPv6 before refreshing evidence.

## Phase 11 · Shared shaping mode lab
Measure both directions during rate suspension and restoration on a shared customer bridge. Keep source checks, translated IPv4, destination isolation and independent paths. Reject an incomplete queue installation while the customer guard is active.

## Phase 11 · UDP mode coverage
Check expiry, renewal, notice access, unsolicited uplink traffic and late replies on both IP families. Require exact nft drop counts, same-socket reopening and a second return to Kahaf policy.

## Phase 11 · Mode transitions with established TCP
Reapply expiry and renewal during OpenWrt mode, reject a broken restore transaction and then restore Kahaf decisions in the isolated dual-stack lab. Test both directions, protected router listeners, personal access and notice-only forwarding.

## Phase 11 · Policy mode transitions in the isolated forwarding lab
Test both switch directions and rejected atomic updates against dual-stack customer, personal and management paths. Verify unchanged billing and usage files and reopened decisions.

## Phase 11 · Scoped restart and exchange
Interrupt a second unpublished directory, verify both abandoned copies remain rejected and retry under a new review. Exchange only the two disposable candidate directories and restart before reversing the exchange. Require unchanged payment, replay and journal checks.

## Phase 11 · Scoped paired candidate
Bind an immutable device selection and measured impact to the original private databases for one staging attempt. Pin both generations during no-replace publication. Verify billing and original history after restart in the networkless guest.

## Phase 11 · Offline scoped history rehearsal
Stream retained device rows into an empty private usage store. Rebuild account days, independently reconcile remaining bytes and counts before commit, and test veto, retry and process exit. Preserve the original daily rows and scheduler state.

## Phase 11 · Bengali traffic impact review
Choose historical devices across report pages or explicitly review all devices. Display exact all-date totals, partial account days and remaining bytes. A one-use recheck never performs cleanup.

## Phase 11 · Traffic impact preview
Calculate affected and retained byte totals across all dates for explicit device and customer pairs or an explicit all-history scope. Separate partially affected account days from days with no remaining devices. No write path or schema change.

## Phase 11 · Paired guest restart
Interrupt the networkless OpenWrt guest on ext4 immediately before paired publication. Require unchanged current and previous histories, rejection of the abandoned directory and a fresh review and retry. Preserve existing dirty-journal checks.

## Phase 11 · Storage preflight
Reject unsafe paths, overflow, limited file capacity and existing outputs before staging. Keep no-replace publication for late collisions. Exercise exact block boundaries, real child process write limits and a full 4 MiB disposable tmpfs.

## Phase 11 · Recovery interruption
Test a real child file-size limit, exit after the ledger copy and exit immediately before publication of the pair. Preserve abandoned copies without exposing them as valid archives and verify fresh independent retry.

## Phase 11 · Paired recovery rehearsal
Hold all four reviewed files through no-replace staging. Recheck paths before publication. Exercise stale reviews, altered privacy, day rollover, handle reuse, destination collisions and two-store rollback after process exit on private generated data.

## Phase 11 · Paired report
Compare a fixed trusted copy with both primary stores through authenticated report-only listeners. Display Bengali date coverage and exact byte totals. Invalidate reviews after permissions or saved files change. Exercise cancellation, logout and restart.

## Phase 11 · Paired impact
Stream account-day and device-day changes with exact bytes. Reject live scheduler state in saved copies. Track four files through review and invalidate after changes, backward time, Dhaka midnight or 120 seconds.

## Phase 11 · Paired private snapshot
Hold a rollback-journal registry read transaction across the history capture. Validate owners against the actual ledger copy and publish both files by one no-replace directory rename. Exercise independent candidate recovery and a registry path change during validation.

## Phase 11 · Separate traffic history
Copy committed daily traffic into an empty private scheduler database. Validate ownership and totals with bounded memory and retain exact 64-bit bytes. Keep transient source state, queued observations and live counter baselines out of the copy.

## Phase 11 · Recovery scope
Compare optional portal settings and acknowledgments. Cancel reviews on the authenticated worker and test restart invalidation. Rehearse offline rollback using disposable directories and a test-only executable.

## Phase 11 · Authenticated private backup review
Compare two billing stores using ordered read-only cursors, including effective receipts and corrected amounts. Bind the staged copy to a short-lived single-use review. Add Bengali controls and stale review checks in both isolated payment lab transports. Never overwrite or activate.

## Phase 11 · Native ledger snapshots
Use SQLite online backup to stage private copies. Validate schema, integrity, foreign keys and revision continuity before publishing a new directory. Exercise concurrent writing, isolated recovery, Bengali note and rate preservation, incompatible files, damage and write limits.

## Phase 10 · IPv6 restart protection
Persist only the trusted producer epoch, revision and time in private lab storage. Revalidate unaffected stations after restart. Reject stale writers and test interruption before and after commit.

## Phase 10 · Independent IPv6 lifetime
Add optional IPv4 continuity during IPv6 withdrawal, snapshot ordering and conflict latching, scoped IPv6 retirement and TCP rate checks on both sides of renewal. Preserve strict paired generation.

## Phase 10 · Dynamic neighbors and TCP tuple reuse
Derive ARP and IPv6 neighbor guards from validated bindings. Exercise delayed advertisements, duplicate ownership, missing successors, cache recovery, both TCP tuple reuses, unrelated connection continuity, atomic failure and reverse handoff. No emulator or live interface changes.

## Phase 10 · TCP and IPv6 download reassignment
Exercise two established TCP downloads, conflicting IPv6 claims, scoped conntrack deletion, replacement traffic classes and wrong-station packet counters. Check payloads and effective rates before and after the transfer. Retain the existing UDP and independent-path tests.

## Phase 10 · File monitoring and return isolation
Integrate stable snapshot rescans with shaping deadlines and exercise dynamic ARP and UDP downloads during IPv4 reuse.

## Phase 10 · Timed refresh and address reuse
Rearm the Linux lab timer on a renewed snapshot, rebuild forwarding and queue rules at expiry and measure both old and new station traffic after address reuse.

## Phase 10 · Lease turnover
Filter expired bindings during a complete lab rebuild. Exercise the final lease expiring, stale class removal and a 2 to 4 Mbps upload change with active senders.

## Phase 10 · Concurrent portal HTTP verification
Add a disposable multi-UID integration test with real authenticated admin review and settings-only publication, customer HTTP stale approval rejection and restart persistence.

## Phase 10 · Settings-only publication
Add a bounded private transfer with atomic monotonic application, exact retry and stale-revision rejection.

## Phase 10 · Portal editor
Connect both isolated web adapters, add Bengali portal preview with single-use save and exercise delivery from the same disposable ledger after admin shutdown.

## Phase 10 · Portal delivery and private review
Read settings and notice together, omit identity text from private acknowledgment proofs and reject stale revisions. Add authenticated, single-use review for Bengali templates and support settings.

## Phase 10 · Portal storage
Validate both Bengali notice variants, restrict dialing to the support number and reject stale acknowledgment after a settings change.

## Phase 10 · Direct portal lab
Serve the Bengali billing notice over a customer-only HTTP endpoint in the disposable topology. Require interface binding, firewall validation, current lease, approved MAC and device. Recheck every acknowledgment with a short-lived one-use form token. Keep management and personal paths independent.

## Phase 10 · Customer billing notices
Add native trusted IPv4 lease resolution, per-account grace acknowledgment, expiry and forced-date logic. Render self-contained Bengali notices from actual balances and configurable text with escaped values and a support-only dial target. Test mobile output and persistence.

## Phase 10 · Pre-NAT shaping
Add an isolated nftables classifier bound to the approved customer interface, Ethernet address and dual-stack source evidence before masquerade. Test the translated source, aggregate traffic cap and unapproved address rejection. Record OpenWrt guest traffic control inventory.
Exercise interrupted replacement, stale MAC and detached account denial and recovery at updated rates.

## Phase 10 · Shaping identity and contention
Require independently validated IPv4 leases and IPv6 station evidence for rate classes in the lab. Exercise three station namespaces behind a transparent bridge. Add a shared capped pool and test priority reversal. Share sanitizer login instrumentation between bootstrap and worker tests.

## Phase 10 · Plan and access review
Add editable fee, end date, grace, block and manual expiry on the two isolated payment transports. Show a warning about the correction boundary and require explicit Bengali confirmation. A new policy revision preserves credit and prior receipts. Separate customer rate revisions store independent up/down presets, custom speeds and priority without changing payment history.
Add an isolated Linux HTB batch generator and dual-stack UDP rate checks. Leave all installed interfaces untouched.

## Phase 10 · Reviewed device bindings
Add Bengali attach, MAC replacement and detach controls on both payment lab transports. Check the displayed binding, profile revision, unique address and cap. Keep the device row and audit trail on detach. No installed route, migration or network changes.

## Phase 10y–10z
Review new customers and profile edits in the isolated writer. Include Bengali controls, plan validation, unlimited cap and session-bound confirmation.

## Phase 10v–10x
Store method and optional reference with the reviewed payment in one transaction. Show these fields on receipts and search across pages without fabricating legacy values.

## Phase 10s–10u
Summarize current-month receipts, due accounts, free plans and active credit. Browse recorded and reversed receipts by customer on both payment lab transports.

## Phase 10p–10r
Add Bengali payment review and explicit confirmation to separate loopback builds. Verify receipt terms, refresh the customer card and require a ledger check after uncertain delivery.

## Phase 10l–10o
Share billing calculations between review and commit. Bind confirmations to an active profile, ledger revision, day and authenticated session. Add a separate private test worker and durable retry tests.

## Phase 10h–10k
Read historical billing revisions, corrections, reversals and resulting credit in both isolated panels. Stop authenticated reads after losing billing file identity or private permissions. Preview renewals by amount or months without posting payments.

## Phase 10e–10g
Step through earlier periods, inspect recorded days and decimal GB alongside exact bytes, and chart the loaded timeline with totals verified at the final page.

## Phase 10c–10d
Label current MACs separately from historical device totals. Open usage from the registered device list and distinguish unavailable history from zero bytes.

## Phase 10b
Open a device timeline from its usage row, change periods and return to the account without sharing cursors.

## Phase 10a
Filter authenticated customer cards, search beyond the first page and clear search data on logout.

## Phase 09z
Ingest bounded counter batches through the scheduler and verify persisted report totals after reopen and replay.

## Phase 09y
Replace manual worker relaunch in the report HTTPS guest with supervised recovery. Verify process identity, listener continuity, socket cleanup and unchanged state.

## Phase 09x
Version existing scheduler stores offline. Keep directory reads available when accounting is absent and disable reports on file replacement until restart. Exercise actual scheduler writes through report delivery.

## Phase 09w
Exercise report delivery across worker failure and recovery over verified HTTPS. Check customer denial on both guest addresses before and after recovery.

## Phase 09v
Translate native usage requests and validate entire report replies before JSON output. Exercise the native TLS listener on loopback and the same adapter inside OpenWrt.

## Phase 09t
Add opt-in loopback usage pages, shared authenticated directory reads, strict duplicate input handling and Chrome coverage.

## Phase 09s
Add a private lab worker for authenticated traffic reports. Bind rotating page handles to one live session and query, cap replies and preserve exact integer fields in the host adapter.

## Phase 09r
Page through historical device totals in stable numeric ID order. Check daily upload and download against the customer aggregate, preserve evidence flags and reject stale page walks after a concurrent commit.

## Phase 09q
Add bounded read-only customer and device usage reports in C. Distinguish pending, incomplete, overdue and unrecorded usage from measured zero bytes. Limit hosted network lab dependencies to Ubuntu feeds.

## Phase 09p
Close individual counter streams, replay captured usage to its original customer across a MAC transfer and distinguish an incomplete close from a confirmed final reading. Report the first overdue Dhaka day.

## Phase 09o
Schedule five-minute usage snapshots and Dhaka midnight closures in the isolated lab. Recover an interrupted batch atomically, reject missing evidence and exercise final capture before MAC replacement.

## Phase 09n
Validate counter identity against a read-only v2 registry. Commit the binding version and time with daily usage. Require a zero baseline for each new counter and an exact midnight sample for continuous streams.

## Phase 09m
Persist daily device and account traffic in a separate SQLite lab database. Exercise transactional recovery and replay the measured OpenWrt interval on the host.

## Phase 09l
Add bounded block reservations, reboot recovery lab, collision denial for unconfirmed new connections and C usage deltas checked against OpenWrt counters.

## Phase 09k
Add boot-scoped grant IDs, a supervised fail-closed handover lab, disjoint connection mark checks and exact UDP tuple recovery probes.

## Phase 09j
Test active IPv4 and IPv6 address transfer with per-grant connection marks in a disposable VM. Extend downstream observations to two DHCPv6 clients.

## Phase 09i
Test IPv6 forwarding through a shared OpenWrt guest with four stations, conflicting claims, address rotation, timeout and independent personal traffic.

## Phase 09h
Add ARM64 OpenWrt guest SQLite crash recovery on a private raw disk and downstream DHCPv6/SLAAC packet checks. Share pinned image inputs across labs.

## Phase 09g
Bind lab producer metadata to the guest boot ID. Add fresh guest replay, host database comparison, dual-stack isolation and upstream SLAAC probes.

# Changelog
## Starter 0.1
Preserved offline emulator 7.3 and added project rules, CI checks, handoff and target verification plan.

## Phase 2
C11 calendar, access state, quotes, payments, corrections, reversal and duplicate guards. GCC/Clang CI with sanitizers and parity checks. No emulator changes.

## Phase 3
Host SQLite v1 ledger and regression suite for persistence, concurrency and crash recovery. No router or emulator changes.

## Phase 4
Transactional v2 migration, customer profiles, multiple MACs, binding audit, retirement, billing policy events and customer-only access decisions. Added host migration, concurrency and rollback tests.

## Phase 5A
Host-only session lifecycle and private read API with OpenSSL, cursor tests and negative tests. No network listener or database migration.

## Phase 5B
Loopback-only HTTPS browser login and read-only C integration. Private offline verifier rotation and synthetic browser tests.

## Phase 5C · native worker checkpoint
Separate Linux C process with authenticated read operations, supervisor-only IPC and offline verifier recovery. No changes to router configuration, v2 schema or emulator.

## Phase 5C.2 · lab checkpoint
Explicit private browser setup, no-replace empty database bootstrap, management-interface socket and isolated IPv4/IPv6 tests. No automatic live configuration.

## OpenWrt package checkpoint
Pinned Filogic SDK validation and C worker APK recipe with QEMU smoke check. No init service or changes to installed devices.

## Native service 0.2.0
Opt-in UCI and procd integration, local Unix socket, lifecycle and APK payload checks. No customer portal or router-side HTTPS listener.

## Service recovery and panel lab
Added a disposable OpenWrt ARM64 procd crash test and an independent host HTTPS client for the service socket. The browser discards stale cards on service errors and requires fresh login. No APK, schema or emulator changes in this checkpoint.

## Native panel 0.3.0
Staged private UI and C CGI, guest authenticated customer and device reads across service recovery, separate Chrome CGI test. No router listener, schema or emulator changes.

## Native HTTPS 0.4.0-r1
Separate disabled-by-default procd listener on a configured management IP and device. Reuse the panel request handlers, private worker and authentication. Add two-link ARM64 guest Chrome and customer ingress tests, IPv4 and IPv6 Linux listener checks and service restart coverage. No emulator, database schema, network configuration or firmware migration.

## Native provisioning 0.5.0-r1
Add offline creation and rotation of private IP certificates. Build matching ARM64 guest APKs from the current and previous source. Exercise package scripts, dependency resolution, disabled defaults, private bootstrap, browser login and removal separately from the Filogic build. Preserve the v7.3 reference, worker protocol and SQLite schema.

## Private browser enrollment 0.6.0-r1
Add a separate one-use HTTPS setup and recovery mode, Bengali step descriptions and buttons, a shared attempt limit and guarded verifier replacement. Test real browser enrollment in a clean guest and recovery after upgrading from PR #14. The regular read-only panel and frozen emulator keep their existing features.

## Phase 09a
Added a dual-stack forwarding lab with C registry snapshots, expiry, payment recovery and personal and management controls. No production code changes.

## Phase 09b
Added a disposable OpenWrt TCP forwarding and firewall reload test. No production payload changes.

## Phase 09c
Added a second OpenWrt guest with three stations sharing one interface, IPv4 and IPv6 reassignment and independent active sessions. No production changes.

## Phase 09d
Added bounded DHCPv4 validation and an isolated dnsmasq lab for duplicate assignments, malformed snapshots and reconnect. No firmware changes.

## Phase 09e
Added isolated lease monitoring, bounded kernel grants, producer and consumer restart checks and a synthetic IPv6 ownership predicate. No deployment.

## Phase 09f
Added read stability checks, producer start identity, private guest NTP and an isolated Linux DHCPv6 and SLAAC test. No production payload changes.
- 09u · Add a diskless OpenWrt ARM64 test for private report recovery and session invalidation.
