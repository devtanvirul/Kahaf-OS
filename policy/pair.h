#ifndef KAHAF_PAIR_H
#define KAHAF_PAIR_H
#include "history.h"

/* Caller supplies trusted private billing.db and usage.db in a private
 * directory, under one coordinator. No browser or live activation API. */
int pair_snapshot(const char *name,sqlite3_int64 now,HistorySummary *out);
int pair_candidate(sqlite3 *reference,const char *name,const char *candidate,
                   sqlite3_int64 now,HistorySummary *out);
#endif
