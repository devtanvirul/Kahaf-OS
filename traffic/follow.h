#ifndef KAHAF_FOLLOW_H
#define KAHAF_FOLLOW_H
#include <sqlite3.h>
#include <stdbool.h>
#include <sys/stat.h>

/* Private stores in the current directory, for programs beside the writer. */
bool follow_private(const char *name,struct stat *st);
bool follow_same(const char *name,const struct stat *old);
bool follow_open(const char *name,int flags,sqlite3 **db);
void follow_close(sqlite3 **db);
/* First column of the first row. Returns an SQLite code. */
int follow_number(sqlite3 *db,const char *sql,sqlite3_int64 *out);
/* Billing restores replace the file by rename. Follow it by identity. A new
 * connection sets the version to -1. False: missing, unsafe or unknown. */
bool follow_billing(sqlite3 **db,struct stat *file,sqlite3_int64 *version);
bool follow_current(const struct stat *file);
#endif
