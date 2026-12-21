#ifndef KAHAF_ROLLUP_INTERNAL_H
#define KAHAF_ROLLUP_INTERNAL_H
#include "rollup.h"

/* Caller owns the transaction and must roll back on any error. */
int rollup_write(sqlite3 *db,int day,const DeviceReading *rows,size_t count);
#endif
