#ifndef KAHAF_USAGE_STORE_H
#define KAHAF_USAGE_STORE_H
#include <stdbool.h>
#include <sqlite3.h>

/* Version an existing scheduler store offline. Never synthesize absent history. */
bool usage_upgrade(sqlite3 *db);
bool usage_current(sqlite3 *db);
#endif
