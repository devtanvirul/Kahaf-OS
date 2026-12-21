#ifndef KAHAF_RATES_H
#define KAHAF_RATES_H
#include "../backend/registry.h"

typedef struct {
    sqlite3_int64 revision;
    int day,down,up,priority;
} Rates;
int rates_init(sqlite3 *db);
int rates_latest(sqlite3 *db,sqlite3_int64 owner,Rates *out);
int rates_check(sqlite3 *db,sqlite3_int64 owner,sqlite3_int64 version,const Rates *input);
int rates_append(sqlite3 *db,sqlite3_int64 owner,sqlite3_int64 version,const Rates *input);
#endif
