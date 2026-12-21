#ifndef KAHAF_ROLLUP_H
#define KAHAF_ROLLUP_H
#include <stddef.h>
#include <sqlite3.h>
#include "usage.h"

/* Dedicated lab database. A device ID denotes one immutable customer binding.
 * Pass one end-of-interval snapshot per device, Dhaka day as YYYYMMDD.
 * Exact retries succeed. Any other error rejects the whole batch. */
typedef struct { uint64_t device; UsageSample sample; } DeviceReading;
int rollup_init(sqlite3 *db);
int rollup_apply(sqlite3 *db,int day,const DeviceReading *rows,size_t count);
#endif
