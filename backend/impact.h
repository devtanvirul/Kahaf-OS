#ifndef KAHAF_IMPACT_H
#define KAHAF_IMPACT_H
#include "storage.h"

typedef struct { uint64_t added,removed,changed; } ImpactRows;
typedef struct {
    ImpactRows customers,devices,ledger,receipts,notes,rates,audit,settings,ack;
    uint64_t current_taka,candidate_taka;
} LedgerImpact;

typedef struct LedgerReview LedgerReview;
/* Private v2 ledgers only. Close on logout, cancellation or stale result.
 * No activation authority. No database handles or paths cross the UI. */
int ledger_review_open(const char *live,const char *candidate,LedgerReview **review);
int ledger_review_read(LedgerReview *review,LedgerImpact *out);
int ledger_review_check(LedgerReview *review);
void ledger_review_close(LedgerReview *review);
#endif
