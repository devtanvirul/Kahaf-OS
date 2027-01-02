# The river · 0.63.0

> History. Since 0.71.0 the panel and the customer page have the look of [PREMIUM.md](PREMIUM.md). The drawn picture, policy/landscape.h and tests/landscape.py are gone, git has them.

Since 0.64.0 the panel has no boat any more and the days left are a ring, see [PORTAL-WORDS.md](PORTAL-WORDS.md). The water, the sheet, the tickets and the picture of the customer pages stay.

On 2026-12-29 the owner asked for a better looking panel and portal with the backend unchanged, saw a sample, and approved it to be built in full and released in place of 0.62.0, which was never published. It replaces the layout of [WATERFRONT.md](WATERFRONT.md). The picture with the two friends, the bridge and the boat stays, and so do the three times of day in Dhaka. No feature, request, billing rule or record changed. The frozen emulator v7.3 is untouched.

## The panel

- **Overview.** The live download is the water of the river, the upload its deep part. The line goes through every measured reading and never above or below its neighbours. The boat sails at the newest reading. Where a reading is missing, the water is missing too. The numbers stand beside it.
- **Customers.** One line for each customer, all with the same columns: name, state, the days left as a boat on its way, the speed now, **Pay** and **Open**. Open shows the sheet with everything else: devices, plan, history, Manage. On a phone the sheet comes from below.
- **Pages.** Each has the same head with the picture. Menu at the left on a computer, at the bottom on a phone. White or night blue paper, one orange main button.
- **Sheet.** Closed by its button, a click beside it, Escape, or a change of page. While it is open the page behind it takes no key and no click.

## The customer pages

- The bill is a ticket under the picture: title, dotted cut, amount or QR, cut, details. A small boat shows how much of the month is left, or that it is over.
- The state stands at the top in words and as a sign, in a white badge.
- After "টাকা পাঠিয়েছি" three steps show what happens next.
- Still without a script, a font, a picture file or a request to elsewhere, and still without "Kahaf OS". The router chooses the colours of the hour for each answer.

Only paths and flat colours, no gradient. `python3 tests/landscape.py --write` makes policy/landscape.h from host/art.js and host/style.css, and tests/landscape.py compares them.

## The app

App 1.4.0 has the same colours and the boat as its icon: mobile/app/res and mobile/core/src/style.css. Nothing else in it changed. Its APK was checked for its signature, contents and permissions, not started on a phone.

## Features kept

Checked by the tests named below, on the new design: sign in, stay signed in, sign out with its reason · live speeds, order, details, pause, interval · customers: search, filter, sort, select several, add, edit, plan, speed limits, devices, block, delete · payments with quick months, correction, reversal, history, receipts · Pay next month · payments to check · guest codes · Bangla QR and open after expiry · portal texts and previews · devices nearby, approval, connection check, router pages · usage by day, week, month, year · backups, encrypted file, restore · Wi-Fi, guest Wi-Fi, channels, DHCP, internet line, outside access · restart, history limit, database, Telegram bot, monitoring · light, dark and system.

## Measured

| | 0.61.0 | 0.62.0 | 0.63.0 |
| --- | --- | --- | --- |
| Packed pages in the package, all nine files | 151,557 bytes | 134,332 bytes | 138,797 bytes |
| Script of the panel, packed | 111,676 bytes | 95,269 bytes | 99,279 bytes |
| Style of the panel, packed | 12,021 bytes | 12,247 bytes | 12,642 bytes |
| Customer page, grace period, one answer | 11,859 bytes | 10,416 bytes | 11,374 bytes |

4 KB more than 0.62.0 for the river, the sheet and the boats, and 13 KB less than 0.61.0, the last published version. The .bin is compressed in blocks, its size stands in the release and in [HANDOFF.md](../HANDOFF.md).

## Tests

tests/live_checks.py looks at every page at eight widths from 320 to 1440 px, compares the shown speeds with sent traffic and goes through payments. tests/billing_panel.sh does every action and measures the contrast in light and dark, now also of the numbers in the river and the names over the picture. tests/portal_service.sh and tests/https.sh read the customer pages. tests/river.cjs checks the three times, tests/landscape.py the one picture. Their steps follow the new places of the buttons, and no check was dropped. One was added: the read-only panel after billing is switched off.

Not tested: the real router and real phones.

## Samples

`node preview/build.mjs` and `node preview/portal.mjs`, see [preview/README.md](../preview/README.md). The second one shows the real customer pages, drawn by the C code of the router with made-up data.

## Rollback

Install 0.61.0. Records and settings are the same. In the source: revert the commit.
