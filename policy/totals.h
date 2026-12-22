#ifndef KAHAF_TOTALS_H
#define KAHAF_TOTALS_H
#include "../backend/admin.h"
#include <stddef.h>

/* Customers of one period, highest total first. Reads only. The request adds
 * the period, how many periods back (2 bytes) and the rows to skip (2).
 * Reply: status, rows, whether more follow, first and last day (4 each) and
 * for each row the customer and the bytes up and down (8 each). */
enum { TOTALS=63, TOTALS_PAGE=8, TOTALS_ROW=24, TOTALS_REPLY=11+TOTALS_PAGE*TOTALS_ROW };
size_t totals_request(Admin *admin,sqlite3 *usage,const unsigned char *in,size_t n,
                      unsigned char *out,int64_t now,int64_t utc);
#endif
