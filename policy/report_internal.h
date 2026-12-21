#ifndef KAHAF_REPORT_INTERNAL_H
#define KAHAF_REPORT_INTERNAL_H
#include "report.h"

/* Shared by the single report and device pager inside a read transaction. */
int report_snapshot(sqlite3 *db,sqlite3_int64 customer,sqlite3_int64 device,
                    sqlite3_int64 now,enum ReportPeriod mode,int offset,UsageReport *out);
#endif
