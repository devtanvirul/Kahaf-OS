#ifndef KAHAF_EPOCH6_H
#define KAHAF_EPOCH6_H
#include "shaping.h"

/* Dedicated private SQLite file, never the ledger. No grants on disk. */
int epoch6_init(sqlite3 *state);
int epoch6_start(sqlite3 *state,uint64_t now,sqlite3_int64 *epoch);
int epoch6_apply(sqlite3 *state,sqlite3_int64 epoch,ShapingFeed6 *feed,
                 ShapingEvidence *e,uint64_t revision,uint64_t observed,
                 const Binding6 *rows,size_t count);
#endif
