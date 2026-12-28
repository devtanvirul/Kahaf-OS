# Phase 2 · C11 billing library
Run `bash tests/billing.sh` at repository root (Linux, GCC or Clang, Node 22). Compile backend/billing.c and include billing.h in host code. No network, heap allocation, clock access, disk writes or external C dependencies. Tests use the unchanged v7.3 JavaScript as a calendar and quote oracle.
- Pass validated business date YYYYMMDD (1000–9999) in the operator's local calendar. Even free plans need a valid end and anchor 1–31. All money is integer taka. Grace -1 means unlimited, 0 means none. Last paid day and final grace day are inclusive. Block overrides forced expiry, free, active, grace and expired.
- billing_amount returns cash required after credit. billing_quote converts total funds into at most 120 complete months and leftover credit. AUTO restarts an overdue plan today, ending one day before the corresponding future date. PAID_END includes arrears. DAILY, the usual one of the panel since 0.57.0, first charges the days with internet since the end (billing_overdue, billing_charge: days × fee / 30, half a taka upwards) and restarts today with the rest. Below one month and those days, everything becomes credit and the days stay due. A correction charges the days up to the payment it replaces. The days end with the grace period or on the day of Account.cut. Month-end clamping preserves the renewal anchor. Only full months clear forced expiry. Never clear a manual block on payment.
- Since 0.60.0 a plan can hold an agreement to pay later (billing_postpone), see [PAY-NEXT-MONTH.md](../docs/PAY-NEXT-MONTH.md). Then DAILY counts whole months from the oldest and no single days, and grace holds the usual days and the last day together: read it with billing_usual and billing_grace_end only.
- billing_pay, billing_undo and billing_correct mutate only after validation. Give each account a nonzero immutable ID and a strictly increasing nonzero request sequence. Reuse the same sequence on retry. Earlier IDs return REPLAY. Reject mutations dated before last_day. State queries allow historical dates. A trusted clock and invalid-time policy remain integration work.
- Only supply trusted, immutable receipts from storage. Never deserialize client-provided snapshots into this API. Use distinct storage for account, original and output receipt. Every external plan edit must increment revision. Concurrent writers must be serialized by storage. Persist account, sequence and receipt together. Use storage.h for process restart persistence.
- Intentional differences from v7.3: correction validates the replacement before applying it, using the supplied business date and renewal basis. It does not undo first. Undoing a correction restores the pre-payment plan. Only the latest unchanged revision is reversible. Undo consumes a revision, so earlier receipts cannot subsequently be undone. UI input limits belong in the future adapter.

## Phase 3
See [SQLite contract and recovery tests](STORAGE.md). Only the storage layer links SQLite.

## Phase 4
See [registry API, migration and rollback](REGISTRY.md). The storage test script also runs the registry suite.

## Phase 5A
See [host authentication and read API](ADMIN.md).
