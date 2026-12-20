#ifndef KAHAF_STORAGE_INTERNAL_H
#define KAHAF_STORAGE_INTERNAL_H
#include "storage.h"
/* Only call within an existing write transaction. */
int storage_initial(sqlite3 *db, uint64_t id, Plan plan);
int storage_expand_ledger(sqlite3 *db);
#endif
