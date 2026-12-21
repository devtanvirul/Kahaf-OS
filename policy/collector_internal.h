#ifndef KAHAF_COLLECTOR_INTERNAL_H
#define KAHAF_COLLECTOR_INTERNAL_H
#include "collector.h"

int collector_schema(sqlite3 *ledger);

/* Both transactions belong to the caller. Roll back on failure. */
int collector_write(sqlite3 *ledger,sqlite3 *registry,sqlite3_int64 end,
                    const Counter *batch,size_t count);
#endif
