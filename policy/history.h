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

#include <stddef.h>
typedef struct { sqlite3_int64 device,customer; } TrafficSelection;
enum TrafficScope { SELECT_DEVICES=1, ALL_TRAFFIC };
typedef struct {
    HistorySummary affected;
    uint64_t removed_days,adjusted_days,remaining_up,remaining_down;
    int as_of_day;
} TrafficImpact;
/* Preview only. A sorted list contains stable IDs, never page offsets.
 * ALL_TRAFFIC requires an explicit scope and no list. */
int history_preview(sqlite3 *src,sqlite3 *registry,sqlite3_int64 now,
                    enum TrafficScope scope,const TrafficSelection *rows,
                    size_t count,TrafficImpact *out);
#ifdef PAIR_OFFLINE_LAB
/* Isolated empty daily-history destination only. Never a live scheduler. */
int history_retain(sqlite3 *src,sqlite3 *reg,sqlite3 *dst,sqlite3_int64 now,
                    enum TrafficScope scope,const TrafficSelection *rows,
                    size_t count,TrafficImpact *out);
#endif
#endif
