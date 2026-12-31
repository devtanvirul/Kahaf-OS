#ifndef KAHAF_DEVICE_TOTALS_H
#define KAHAF_DEVICE_TOTALS_H
#include "../backend/admin.h"
#include <stddef.h>

/* Counted data of every registered device in one period, in the order of the
 * MAC. Reads only. The request adds the period (0 day, 1 week, 2 month, 3 year,
 * 4 everything that is kept), how many periods back (2 bytes, zero with 4) and
 * six bytes: continue after this MAC. Reply: status, rows, whether more follow,
 * first and last day of the period (4 each), the oldest day that is kept (4,
 * zero without any record), then rows of MAC (6), days with a record (4) and
 * bytes up and down (8 each). A device without a record in the period has zero
 * days, which is not the same as zero bytes. The records belong to the place of
 * the device at its customer, so a replaced device continues the count. */
enum { DEVICE_TOTALS=110, DEVICE_TOTALS_PAGE=60, DEVICE_TOTALS_ROW=6+4+8+8, DEVICE_TOTALS_KEPT=4,
       DEVICE_TOTALS_REPLY=1611 };
size_t device_totals_request(Admin *admin,sqlite3 *db,sqlite3 *usage,const unsigned char *in,size_t n,
                             unsigned char *out,int64_t now,int64_t utc);
#endif
