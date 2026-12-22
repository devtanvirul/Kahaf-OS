#ifndef KAHAF_SNAPSHOT_H
#define KAHAF_SNAPSHOT_H
#include "storage.h"

/* Caller owns one private local working directory and a trusted open
 * store. Publish new directories only. Never install or replace live data. */
int ledger_snapshot(sqlite3 *source,const char *name);
int ledger_recover(sqlite3 *reference,const char *snapshot,const char *name);
/* Checks one stored snapshot against itself. No table layout is assumed. */
int ledger_check(const char *snapshot);
/* The same check, and the table layout must match the trusted reference. */
int ledger_usable(sqlite3 *reference,const char *snapshot);
#endif
