# Pay next month
Since 0.60.0, asked for by the owner on 2026-12-28 and approved after three layouts. Some customers leave a month unpaid and pay two together. After a phone call the owner writes down until when the customer keeps the internet, and the customer page shows the unpaid months with their total.

## What the owner does (panel)
- **Pay next month** on the card of a customer in the grace period or after expiry, on the Overview and on Billing. It asks for the last day with internet, at most 366 days ahead, and shows what will be due on it before "Confirm".
- **Pay** and **Collect** open "Collect bill" when whole months are due (since 0.70.0, asked for by the owner on 2027-01-01). The owner types any amount, for example 375 of 800. The form shows up to which day that pays, what stays due, and the last day with internet: the day agreed on, else the next day 5 of a month or the grace day of the billing settings. One press saves the day and the payment. The usual form is one link away. It still opens by itself for a plan that runs, and for one month with the price of overdue days.
- **Paying next month** on Billing lists these customers with the months, the total and the last day. There the day can be changed, the line can be turned off now, or the usual grace days come back.
- A payment goes the usual way, with the months that it buys shown before it is confirmed.

Nothing here happens by itself. A customer without such an agreement expires after the usual grace days, as before.

## What the customer sees (Bengali)
1. Until the last day, the page comes on each new connection as in the grace period ([REMINDER.md](REMINDER.md)): the unpaid months, each with its dates and price, the total, and "বিল দেওয়ার শেষ তারিখ". The internet keeps working.
2. After it, the page of an expired plan: first the months and the total, then a button to the QR ([PAYMENT-QR.md](PAYMENT-QR.md)).
3. After the payment: "বিল পরিশোধ হয়েছে".

## Rules
- Every month that has begun is due in full, without extra days. Example: 500 taka, paid through 25/12. On 26/12 500 are due, from 26/01 1,000.
- Once the line is off, no further month is added.
- Less than all months clears the oldest ones. The last day stays. What is less than a month counts toward the next one. Pages show it as days, 30 to a month: 375 of 800 at 200 a month pays one month and 26 days. The months of the plan do not move by it.
- When everything is paid, the days that the line was off are added to the paid through date, and the usual grace days hold again.
- If the line was off already when the agreement is made, those months stay due, since 0.70.0. "Do not charge the days without internet" moves the plan end by them, as it always was before.
- Credit that is worth whole months clears the oldest ones with the next day or payment, and is shown that way before.
- "Collect bill" saves the day first and the payment second, so the payment is the newest entry and can be reversed. If the payment is refused in between, only the day is saved and the form says so.
- A blocked customer has to be unblocked first. Free customers have nothing to agree on.

## Where it is
| What | Where |
| --- | --- |
| Rules | backend/billing.c: `billing_postpone`, `billing_months`, `billing_month`, `billing_kept` |
| Review | operation 86 (the highest bit of the day asks to leave out the days off), `/api/postpone`, `postpone_prepare` in policy/customer_review.c. Confirmed like every change of a customer, by operation 15 |
| List | operation 87, `/api/postponed`, policy/payment_worker.c |
| Panel | host/later.js, host/collect.js |
| Customer page | policy/portal.c, policy/portal_page.c |

The records keep their form. The agreement is in the grace value of the plan: 10,000 × (usual grace days + 2) + the days from the plan end to the last day with internet. Usual values are far below 10,000.

## Rollback
An older package reads such a value as a grace period of many years, so the customer would stay online. Before going back to 0.59.0 choose "Back to the usual grace days" for everybody on the list "Paying next month", until it is empty. The same holds before a backup of 0.60.0 is restored on an older package.

A blocked customer keeps the agreement but is not on the list: unblock, end it, block again. If something was forgotten, set the grace days under Manage, Plan and access, on the older package.

## Tests
`tests/billing.sh` (months, part payments, days off, correction and undo), `tests/policy/customer_review.c`, `tests/policy/portal.c`, `tests/portal_service.sh` (pages of a phone), `tests/live_checks.py` (panel in Chrome). All with made-up data. Not tried on the real router.
