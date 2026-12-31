# Monthly collection

The existing tariff stays on until the owner changes it. Before upgrading, make and download an encrypted Billing backup and keep the prior firmware and recovery instructions. Under Billing → Billing settings turn off “Charge extra for overdue days”. The same control on a customer sheet overrides the default. Saving reloads the panel. Update any manually written portal note about extra money after checking the saved setting.

In monthly-only mode the day after each paid-through date opens the next billable month. Unpaid months accumulate even while disconnected. A fee of 250 through 30 December therefore requires 250 on 31 December, not 258. One full payment extends to 30 January. A partial payment stays as credit. February clamps the day while preserving the anchor. Pay next month keeps its own agreement. There is no change to blocking, grace dates, or prior receipts. The firmware still limits a single quote to 120 months.

Billing → Collection list reads three accounts per request. Search, filter, sort or export the matching accounts. The monthly fee total is a sum of current plan prices. It does not measure cash received. The promised amount is part of outstanding. Exported CSV contains private customer and MAC data. Keep it offline and private. The existing recorded-receipt summary excludes reversals.

The first tariff change creates an optional STRICT table in the existing database transaction. Each choice appends a sequence, owner (0 for the default), router day and mode. An edit using an old sequence is refused. Earlier databases need no update on read. Snapshot comparison permits this exact table definition to be absent in a legacy backup. All other schema checks remain in place. Restoring a pre-setting backup restores the previous behavior. To revert without restoring old payments, reset exceptions to inherit, enable daily charges and close open forms. Old firmware does not apply monthly-only rules.

## Verification

Run tests/billing.sh, tests/storage.sh and tests/check.sh, then the isolated live_panel.sh and billing_panel.sh on a Linux test host with namespaces. Check both modes against a customer portal and a payment preview before installing on hardware. Do not test payment mutations on production data.

## Group changes

Customers → Select customers → Edit selected plans. Only checked, visible customers take part. Up to 50. Leave unused fields blank. To move 31 December to 30 December while keeping 5 January as the last day of grace, fill both dates. The preview shows every customer and both states. Existing payment promises must be handled individually. Each accepted row replaces the review token. The writer checks the ticket, two-minute deadline, profile and ledger versions, then saves the entire set or nothing. The optional plan_batch table links immutable plan revisions. Billing → Undo last plan batch opens an inverse preview. A newer ledger entry for any participant, a retired account or an anchor that cannot be reproduced prevents reversal. Restoring creates another batch.
