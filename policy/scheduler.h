#ifndef KAHAF_SCHEDULER_H
#define KAHAF_SCHEDULER_H
#include "collector.h"
#include <stdbool.h>

/* Dedicated lab ledger. A single event loop calls usage_tick on wakeup.
 * Source returns an exact observed timestamp, including for archived samples.
 * MAC strings must remain valid until the call returns. */
typedef struct {
    sqlite3_int64 stamp;
    size_t count;
    Counter rows[256];
} Snapshot;
typedef int (*UsageSource)(void *context,sqlite3_int64 requested,Snapshot *out);

int schedule_init(sqlite3 *db);
/* Wake at this UTC second, or immediately for pending or archived work. */
int usage_next(sqlite3 *db,sqlite3_int64 now,sqlite3_int64 *due);
int usage_drain(sqlite3 *db,sqlite3 *registry);
/* Force a closing reading before changing a binding. Only proceed on success.
 * SQLITE_NOTFOUND means the requested reading was unavailable.
 * SQLITE_BUSY also signals more archived days to process on a later tick. */
int usage_tick(sqlite3 *db,sqlite3 *registry,sqlite3_int64 now,bool force,
               UsageSource source,void *context);
/* One blocking iteration for the lab runner. No lock held during sleep. */
int usage_wait_tick(sqlite3 *db,sqlite3 *registry,UsageSource source,void *context);
#endif
