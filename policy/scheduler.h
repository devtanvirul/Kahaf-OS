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
    Counter rows[USAGE_BATCH];
} Snapshot;
typedef int (*UsageSource)(void *context,sqlite3_int64 requested,Snapshot *out);

typedef struct {
    int pending, closing, retired, incomplete;
    int overdue_day; /* first unclosed Dhaka YYYYMMDD, zero if none */
    sqlite3_int64 boundary; /* UTC second of that missing reading */
} UsageStatus;

typedef struct {
    enum { USAGE_CLOSING, USAGE_FINAL, USAGE_INCOMPLETE } state;
    sqlite3_int64 customer,binding,committed_at; /* last delivered reading */
} UsageClosure;

/* Recheck after restart. Only USAGE_FINAL confirms a complete close. */
int usage_closure(sqlite3 *db,sqlite3_int64 device,UsageClosure *out);
int usage_status(sqlite3 *db,sqlite3_int64 now,UsageStatus *out);
/* Quiesce the source first. Detach only after the final batch commits.
 * Device IDs closed here cannot re-enter this ledger. */
int usage_finalize(sqlite3 *db,sqlite3 *registry,sqlite3_int64 now,
                   sqlite3_int64 device,sqlite3_int64 binding,UsageSource source,void *context);
/* For an already unbound device without a final reading. Preserve the gap. */
int usage_retire_detached(sqlite3 *db,sqlite3 *registry,sqlite3_int64 device);
int schedule_init(sqlite3 *db);
/* Wake at this UTC second, or immediately for pending or archived work. */
int usage_next(sqlite3 *db,sqlite3_int64 now,sqlite3_int64 *due);
int usage_drain(sqlite3 *db,sqlite3 *registry);
/* Force a closing reading before changing a binding. Only proceed on success.
 * SQLITE_NOTFOUND means the requested reading was unavailable.
 * SQLITE_BUSY also signals more archived days to process on a later tick. */
int usage_tick(sqlite3 *db,sqlite3 *registry,sqlite3_int64 now,bool force,
               UsageSource source,void *context);
/* Packaged collector. One transaction for a complete observed batch, using
 * the same binding, epoch and day checks as usage_tick. Drain a queue first.
 * Counters live in the kernel, so a separate durable capture gains nothing
 * and doubles the flash writes. The caller owns the timing: take a sample at
 * each Dhaka midnight, or give every stream a new epoch after missing one.
 * A sequence of 1 marks the affected days in usage_gap. A stream may be left
 * out only when the registry no longer supports its binding. */
int usage_commit(sqlite3 *db,sqlite3 *registry,const Snapshot *batch);
/* One blocking iteration for the lab runner. No lock held during sleep. */
int usage_wait_tick(sqlite3 *db,sqlite3 *registry,UsageSource source,void *context);
#endif
