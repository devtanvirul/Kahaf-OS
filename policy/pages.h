#ifndef KAHAF_PAGES_H
#define KAHAF_PAGES_H
#include "report.h"
#include <stdbool.h>

enum { USAGE_PAGE_MAX=16 };
typedef struct {
    sqlite3_int64 device;
    UsageBucket period;
} DeviceUsage;

typedef struct {
    UsageBucket account;
    DeviceUsage rows[USAGE_PAGE_MAX];
    int count;
    bool more;
} UsagePage;

/* Private caller state. Zero before starting. Keep the same dedicated open
 * connection, scope and clock. Never deserialize this from client input. */
typedef struct {
    sqlite3 *db;
    sqlite3_int64 customer,now,version,after;
    enum ReportPeriod mode;
    int offset;
    UsageBucket account;
    bool done;
} UsagePages;

/* SQLITE_OK returns a page (possibly empty). SQLITE_DONE after the last one.
 * SQLITE_ABORT means discard all pages and restart. SQLITE_MISMATCH means
 * daily account and device evidence disagree. Errors leave both outputs intact. */
int usage_devices(sqlite3 *db,sqlite3_int64 customer,sqlite3_int64 now,
                  enum ReportPeriod mode,int offset,int limit,
                  UsagePages *pages,UsagePage *out);
#endif
