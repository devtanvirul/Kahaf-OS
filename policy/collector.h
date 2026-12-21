#ifndef KAHAF_COLLECTOR_H
#define KAHAF_COLLECTOR_H
#include "rollup.h"

typedef struct {
    sqlite3_int64 device, binding; /* device.id and latest binding audit version */
    const char *mac;              /* canonical registry spelling */
    uint64_t epoch, sequence, up, down;
} Counter;

/* Isolated lab. Use a private rollup_init ledger and a separate read-only
 * v2 registry. End timestamps are UTC seconds. Start each epoch at zero. */
int collect_usage(sqlite3 *ledger,sqlite3 *registry,sqlite3_int64 end,
                  const Counter *batch,size_t count);
#endif
