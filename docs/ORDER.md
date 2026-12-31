# The order of the pages · 0.67.0

On 2026-12-31 the owner asked for a panel that is easier to manage, page by page, in the look that it has. The same day the owner reported that the panel opens very slowly over ZeroTier on mobile data. Both are in this version. Colours, picture, rules of billing and access, and the owner's words on the customer pages are the same.

## What moved

- **Overview.** One row with the state of the internet line, access by plan, data counting, storage, memory and clock comes first, with the time of the reading. Then today's tasks and "Needs attention", then the live graph. Each box and each task opens the list or the setting behind it. The counts are smaller boxes, 52 px high on a phone.
- **Customers.** Search, filters, sort and groups stand together. Closing a customer leads back to the same line of the same list. The sheet of a customer keeps name, Pay, Edit and Portal in sight, and "Add customer" keeps the place of the device list free while it loads.
- **Devices.** Search and filters above the list, a link to the customer, and the counted data of each device in the chosen period or since the records began. "No records" and 0 bytes are different words.
- **Usage charts.** Period, unit, legend, totals and axes together, the whole period at once, the same numbers as a table. Missing, incomplete, coming and zero parts have their own signs.
- **Billing.** Collect first, then reports and expenses, then settings and rare steps.
- **Backups.** The newest copy, where it is and what it holds come first. Restore is a part of its own.
- **Bangla QR and Portal texts.** Preview, state and Save together. "Saved" or "Not saved yet" beside the editor. "Edit text & phone" in a preview opens the right group.
- **Router test, Network, System, Database, Firmware update.** Result and state first, named parts with a row of links, a direct way to the page that solves a fault. Edits that are not saved are named beside Save, with "Undo edits".
- **Customer page.** Smaller picture and one screen for the amount and the QR. The details of the bill fold, on pages that stay open. Two columns from 860 px.

The rules are in host/order.js and host/order.css, the charts in host/charts.js.

## Why the panel was slow

Each request opened a connection of its own, which costs three round trips before the first byte, and the Overview sent 58 requests, most of them one after the other. At 200 ms for each round trip nearly half a minute passes.

- One connection now takes many requests (native/panel/https.c, see [HTTPS.md](../openwrt/HTTPS.md)).
- Four reads answer several questions at once (native/panel/bundle.h): customers by the dozen, a whole chart, the balances, and the data of all devices. They only read, and each question passes the same check of the session as before.
- Pages ask for their parts at the same time.

Measured on a computer with a made-up link of 200 ms and 600 KB/s, 390 px, made-up customers:

| | 0.66.0 | 0.67.0 |
| --- | --- | --- |
| Sign-in page can be used | 3.4 s | 2.3 s |
| Overview complete after signing in | 28.9 s | 2.6 s |
| Requests of the Overview | 58 | 31 |
| Connections of one visit to five pages | 200 | 32 |
| Last request of Customers starts after | 6.8 s | 0.5 s |
| Of Billing | 6.2 s | 0.3 s |
| Of Devices | 5.2 s | 0.5 s |
| Of Usage | 7.2 s | 0.2 s |

The price: script of the panel 138 KB packed instead of 125, style 17 KB instead of 14. The browser keeps both. A customer page is about 1 KB longer.

## Data of each device

Operation 110 (policy/device_totals.c) reads what the counter already keeps, and writes nothing. A device has its records since the version that began to count, at most as long as the usage history is kept. The page names the first day. Traffic of the router itself and of devices without a customer is not counted. Traffic between two devices of the same Wi-Fi does not pass the router.

**The usage history is not in the billing backup.** It stays on the router over a firmware update with "Keep settings", and is lost with the router. The Backups page says so. The billing copy also does not hold the owner's words, the Bangla QR, the password of the panel and the network settings.

## Records

No table, file or setting changed. tests/upgrade.sh takes made-up customers from 0.54.0 to this version and back and compares the records.

## Tests

- tests/wire.py inside tests/billing_panel.sh: many requests on one connection, the longest waiting one gives way, and the bundled reads against the single ones.
- `arranged` in tests/live_checks.py inside tests/live_panel.sh: health row, ways back, data of each device, named parts, unsaved edits, result of the router test.
- tests/portal/unit.c: which customer pages may fold the bill.

Not tested: the real router, a real phone, the real ZeroTier link.

## Rollback

Install 0.66.0, or revert the commit. Records and settings are the same, nothing has to be changed first.
