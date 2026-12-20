# Next coding task
Create a host-only C library with deterministic date and money inputs, no router dependencies. Explicitly pass local business date, paid-through date, anchor, fee, credit, grace, forced expiry and block. Use checked integer taka arithmetic. No system clock reads in the pure model.
Test blocked > forced expired > free > active > grace > expired against js/02-model.js. For a paid-through date of 18 Dec 2026 and 5 days, Dec 18 active, 19–23 grace, 24 expired. Test 0 and unlimited grace, leap years, month end and clock rollback.
Test fee 700, receipt 2150 -> 3 months and 50 credit. Verify partial payment, existing credit, advance from paid end vs today, duplicate request, reversal of latest unchanged payment and rejection of stale reversal. Manual blocks survive payment. Use js/11-billing.js as reference. Flag differences instead of silently changing rules.
Add host build with warnings as errors, sanitizers and tests to CI. No installation or network access.
