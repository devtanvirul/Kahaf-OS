#ifndef KAHAF_REPORT_H
#define KAHAF_REPORT_H
#include <stdint.h>
#include <sqlite3.h>

enum ReportPeriod { REPORT_DAY, REPORT_WEEK, REPORT_MONTH, REPORT_YEAR };
enum ReportFlag {
    REPORT_UNRECORDED=1, REPORT_IN_PROGRESS=2, REPORT_PENDING=4,
    REPORT_OVERDUE=8, REPORT_INCOMPLETE=16
};

typedef struct {
    int first,last; /* inclusive Dhaka dates, YYYYMMDD */
    int elapsed,recorded; /* calendar days through today, days with evidence */
    unsigned flags;
    uint64_t up,down,total;
} UsageBucket;

typedef struct {
    UsageBucket period;
    int count;
    UsageBucket buckets[31]; /* days for day/week/month, months for year */
} UsageReport;

/* All customers together, with device 0 only. Never a customer ID. */
enum { REPORT_EVERYONE=-1 };

/* Dedicated read-only scheduler ledger. Device 0 selects account totals.
 * now is UTC seconds. Offset 0 selects this period, -1 the previous one.
 * No output on failure. A missing row is never proof of zero consumption. */
int usage_report(sqlite3 *db,sqlite3_int64 customer,sqlite3_int64 device,
                 sqlite3_int64 now,enum ReportPeriod mode,int offset,UsageReport *out);

/* First and last day of a period, YYYYMMDD. */
int usage_range(sqlite3 *db,sqlite3_int64 now,enum ReportPeriod mode,int offset,int *first,int *last);
#endif
