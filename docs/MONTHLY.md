# Monthly collection

The existing tariff stays on until the owner changes it. Before upgrading, make and download an encrypted Billing backup and keep the prior firmware and recovery instructions. Under Billing → Billing settings turn off “Charge extra for overdue days”. The same control on a customer sheet overrides the default. Saving reloads the panel. Update any manually written portal note about extra money after checking the saved setting.

In monthly-only mode the day after each paid-through date opens the next billable month. Unpaid months accumulate even while disconnected. A fee of 250 through 30 December therefore requires 250 on 31 December, not 258. One full payment extends to 30 January. A partial payment stays as credit. February clamps the day while preserving the anchor. Pay next month keeps its own agreement. There is no change to blocking, grace dates, or prior receipts. The firmware still limits a single quote to 120 months.

Billing → Collection list reads eighteen accounts per request. Search, filter, sort or export the matching accounts. The monthly fee total is a sum of current plan prices. It does not measure cash received. The promised amount is part of outstanding. Exported CSV contains private customer and MAC data. Keep it offline and private. The existing recorded-receipt summary excludes reversals.

The first tariff change creates an optional STRICT table in the existing database transaction. Each choice appends a sequence, owner (0 for the default), router day and mode. An edit using an old sequence is refused. Earlier databases need no update on read. Snapshot comparison permits this exact table definition to be absent in a legacy backup. All other schema checks remain in place. Restoring a pre-setting backup restores the previous behavior. To revert without restoring old payments, reset exceptions to inherit, enable daily charges and close open forms. Old firmware does not apply monthly-only rules. 0.65.0 and older open the live records with the new tables, but restore a backup only when it has exactly the same tables. So restore a backup from before the setting while this version still runs, then go back.

## The settings that the owner asked for

Billing → Billing settings → **Use the recommended settings** fills in: extra charge Off, bills to day 30, grace through day 5 of the next month. Save is still needed. A part payment, an advance payment, turning off after the grace period and "counts only after the owner confirms" need no switch: they are always on. Unpaid months carry forward. Every customer can have other settings on the Billing tab.

Open point: with bill day 30 the first renewal of a customer whose plan ends inside a month runs to day 30 of the next month for one fee, 5 January to 28 February for example (54 days). Until the owner has decided how that short period is charged, set only the extra charge to Off and leave both days unchanged.

## Summary, notes and corrections

- Collected, discounts and expected belong to the chosen month. Expected is the sum of the monthly fees of all accounts with a bill, as on the last day of that month or today. The collection rate can pass 100 percent, because an advance payment counts in the month in which it came. Outstanding, previous dues, promised and advance balance are always as of now. Promised and previous dues are parts of outstanding.
- Groups and notes are in the table customer_card, the ten newest versions of each customer. They go when the customer is closed.
- Corrected details of a receipt are in receipt_edit. The amount, the balance and the expiry never change there: for those use Correction or Reverse payment. Every report uses the corrected day and method.
- Names of devices are in device_label.
- These three tables appear in billing.db with the first entry, so an upgrade alone changes nothing in it. Backups hold them, and older backups without them restore. Reading and writing: policy/extra.h, operations 106 to 109.
- The list of other routers is the file `conflicts` beside billing.db, at most 32, written at most every half hour for one that stays.
- The daily copies are `daily-1` (newest) and `daily-2`. Made within a minute after midnight in Dhaka or after the start, not while somebody reviews or restores a copy, and once more after an hour if it failed.

Not built: an artificial assistant or a programming interface, which the owner put last. Devices without a customer are listed while the router knows them, not over months. Temporary access is the guest code of a free customer.

## Verification

Run tests/billing.sh, tests/storage.sh and tests/check.sh, then the isolated live_panel.sh and billing_panel.sh on a Linux test host with namespaces. Check both modes against a customer portal and a payment preview before installing on hardware. Do not test payment mutations on production data.

## Group changes

Customers → Select customers → Edit selected plans. Only checked, visible customers take part. Up to 50. Leave unused fields blank. To move 31 December to 30 December while keeping 5 January as the last day of grace, fill both dates. The preview shows every customer and both states. Existing payment promises must be handled individually. Each accepted row replaces the review token. The writer checks the ticket, two-minute deadline, profile and ledger versions, then saves the entire set or nothing. The optional plan_batch table links immutable plan revisions. Billing → Undo last plan batch opens an inverse preview. A newer ledger entry for any participant, a retired account or an anchor that cannot be reproduced prevents reversal. Restoring creates another batch.

## Recurring dates, adjustments and statements

For monthly-only plans, choose a day for future renewals and a grace day in the following month. A customer using the default inherits both. A personal override owns both fields. Existing dates do not move when this preference is saved. The payment preview shows the effect of a renewal. A missing day in February uses the last day and the selected day returns in March.

Use Adjust balance for a documented correction, discount, waiver or refund already made. Use Pay to collect real money. Adjustments append a plan revision and a linked journal row, never a cash payment. A partial discount stays in credit until there is enough for a complete period. The writer checks the proposed balance and expiry again before saving. A rejected or stale approval never applies twice. Reversed receipts are excluded from the business report. A receipt whose details were deleted cannot be counted by these reports. A deleted receipt does not undo the original payment. Select Reverse payment on the latest receipt for a balance reversal.

The optional journal table is in billing backups. A report is a statement of the selected dates, not a historical snapshot of every invoice. The cash total excludes discounts and adds no promised amount. Net cash subtracts recorded expenses and refunds. The portal editor keeps up to five earlier versions for the current session only.

## Browser access

In Billing → Browser sessions, enable simultaneous sessions on a trusted device. This allows up to four active browser sessions until the writer restarts or you sign out everywhere. A new tab on the same origin can reuse an open sharing tab's page proof with its HttpOnly cookie. Signing out of a shared browser session ends that session. A page times out after 30 minutes without input. The server enforces its own idle and absolute limits. Review one operation at a time, since a second review can invalidate a pending one.

Sign out everywhere rotates the private device epoch on disk, invalidating remembered browser keys as well as active browser sessions. This does not revoke the Telegram bot or notification-only keys. Keep device.epoch in the private state directory across upgrades. Removing it could reactivate old trusted-device keys until their expiry. Change the administrator password before downgrading or restoring an earlier copy of that directory.

Bulk review also accepts an extra-charge override. Switching away from a personal monthly schedule clears its anchor preferences. Undo restores both preferences. A newer tariff change invalidates an open review and blocks undo of an earlier batch.
