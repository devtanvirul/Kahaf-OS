#ifndef KAHAF_INGEST_H
#define KAHAF_INGEST_H
#include "scheduler.h"

/* The trusted grant owner supplies this complete mapping, separately from
 * the counter payload. A station key is never a customer or device ID. */
typedef struct {
    uint64_t key;
    sqlite3_int64 device,binding;
    const char *mac;
    uint64_t epoch,sequence;
} Meter;

/* One bounded sample, one line per meter: decimal key, up, down and LF.
 * Input may be reordered but must cover the mapping exactly once. */
int ingest_usage(sqlite3 *db,sqlite3 *registry,sqlite3_int64 stamp,
                 const Meter *map,size_t count,const char *data,size_t bytes);
#endif
