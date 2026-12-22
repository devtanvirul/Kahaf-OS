#ifndef KAHAF_HISTORY_H
#define KAHAF_HISTORY_H
#include <sqlite3.h>
#include <stdint.h>
typedef struct {
    uint64_t days_by_customer,device_rows,up,down;
    int first,last;
} HistorySummary;
/* Trusted private, offline usage stores. Only daily rows may be copied.
 * An empty target remains isolated until independently provisioned. */
int history_copy(sqlite3 *source,sqlite3 *registry,sqlite3 *target,
                 sqlite3_int64 now,HistorySummary *out);
/* Both read-only transactions are already held by the review coordinator. */
int history_inspect(sqlite3 *src,sqlite3 *registry,sqlite3_int64 now,HistorySummary *out);
#endif
