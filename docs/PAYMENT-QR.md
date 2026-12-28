# Payment QR on the customer page
Since 0.59.0, asked for and designed with the owner on 2026-12-28. Customers scan the owner's Bangla QR on the billing portal, say that they have paid, and the owner confirms. Off until a QR is saved.

## What the customer sees (Bengali)
1. Grace period: the reminder has a button "QR দিয়ে বিল দিন", which leads to the page with the QR. The internet keeps working.
2. Plan ended: the page shows the bill, the QR, the name of the payee and three steps: screenshot, open the QR scanner of bKash, Nagad or any bank app, send the amount.
3. "টাকা পাঠিয়েছি" opens three fields: the name, the amount and the last four digits of the number the money came from. A TrxID is not asked, by the owner's decision.
4. The page waits. It changes by itself after the owner's answer: paid, or "টাকা পাওয়া যায়নি".

"Kahaf OS" is not written on the customer page. A network name that the owner chose is.

## What the owner does (panel)
- **Bangla QR** page: a PNG or JPG of the QR, the name under it, who sees it. The picture stays in the browser. host/scan.js reads it, and only the modules of the code, drawn clean, go to the router. A QR that is no Bangla QR, or one with a fixed amount, is named as such before saving.
- **Open after expiry** on the same page: bKash, Nagad and WhatsApp text, further website names, and the speed of each device.
- **Payments to check** on the Overview: name, amount, time and last digits, next to what is due. "Received, turn on" records the payment through the usual review and confirmation, with "Bangla QR" and the digits as reference. "Not found" tells the customer.
- The [app](../mobile/README.md) 1.1.0 notifies about new ones. It looks about every 15 minutes.

## Rules
- A request opens nothing. Only the owner's confirmation does.
- One open request for each customer. After three "Not found" in one day there is no further one until the next day.
- Less than the bill is kept as credit and renews nothing.
- In the grace period the bill grows at midnight. Who sent the whole bill of yesterday has paid it, also when the owner confirms today.
- Any other change of the account, a payment by hand for example, settles the request.

- With an agreement to pay next month the months come first and the QR is behind a button, see [PAY-NEXT-MONTH.md](PAY-NEXT-MONTH.md). The bill then grows by whole months.

## Where it is
| What | Where |
| --- | --- |
| Settings and QR, 1,606 bytes | `payqr` in the folder of billing.db, policy/payqr.c |
| Requests, at most 512 | `payclaims` there, policy/claims.c |
| Operations 82 to 85 | policy/told.c, routes `/api/payqr`, `/api/payqr-save`, `/api/claims`, `/api/claim-refuse` |
| Pages | policy/portal_page.c, `/paid` and `/sent` in portal/portal.c |
| Open addresses | enforce/open.c and enforce/gate.c, see [SERVICE.md](../openwrt/SERVICE.md#open-after-expiry) |

Both files are private to the billing account. An upgrade that keeps settings and a LuCI backup hold them. **The billing backups of the panel do not**: after a restore on another router, choose the QR picture again.

## Limits
- The names of bKash, Nagad and WhatsApp were read from the public DNS on 2026-12-28. Their apps may use more, and Google services are not opened. Not tried with a real app. An app that does not load needs mobile data or its names under "Extra addresses".
- Bank apps: the QR works with any that reads Bangla QR, but after expiry only the listed names are open.
- A phone may use mobile data for apps while the sign-in page is unanswered. That is its own choice and does no harm here.
- Addresses of large hosts are shared. A site at the same address as an open name can be reachable too. The speed limit keeps this small.
- IPv4 only, like the rest of the notice page.

## Rollback
Switch both cards off, or go back to 0.58.0: it ignores the two files, and its records did not change form.

## Tests
`tests/scan.cjs` (the reader against codes of another program), `tests/portal_service.sh` (pages, wrong input, three refusals, the price of the day, restore), `tests/policy_service.sh` (what is open after expiry and what stays closed), `tests/live_checks.py` (panel in Chrome), `tests/policy/payment.c`, `mobile/core/src/watch.rs`. All with made-up data.
