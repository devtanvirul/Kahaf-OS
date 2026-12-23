#ifndef KAHAF_HOURS_H
#define KAHAF_HOURS_H
#include <sqlite3.h>
#include <stdbool.h>

/* Usage of each customer in two-hour parts of the last days, in a store of its
 * own beside usage.db. The collector writes it, the panel reads it. It is a
 * detail for the charts: every total comes from usage.db, and losing this file
 * loses nothing else. Customer 0 has no bytes. Its row says that the collector
 * was counting in that part of the day. */
#define HOURS_NAME "hours.db"
#define HOURS_SCHEMA "PRAGMA application_id=0x4b484f55;PRAGMA user_version=1;" \
    "CREATE TABLE hour(day INTEGER NOT NULL,slot INTEGER NOT NULL,customer INTEGER NOT NULL," \
    "up INTEGER NOT NULL,down INTEGER NOT NULL,PRIMARY KEY(day,slot,customer)) STRICT,WITHOUT ROWID"
enum { HOURS_SLOTS=12, HOURS_SLOT=7200, HOURS_DAYS=8 };
/* An open connection to such a store, and not to something else. */
bool hours_known(sqlite3 *db);
#endif
