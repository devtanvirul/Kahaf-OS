#ifndef KAHAF_COLLECTOR_INTERNAL_H
#define KAHAF_COLLECTOR_INTERNAL_H
#include "collector.h"

enum BindingCheck { CURRENT_BINDING, QUEUED_BINDING };
int collector_schema(sqlite3 *ledger);

/* Both transactions belong to the caller. Roll back on failure. */
int collector_write(sqlite3 *ledger,sqlite3 *registry,sqlite3_int64 end,
                    const Counter *batch,size_t count,enum BindingCheck check);
#endif
