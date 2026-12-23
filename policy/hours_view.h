#ifndef KAHAF_HOURS_VIEW_H
#define KAHAF_HOURS_VIEW_H
#include "../backend/admin.h"
#include <stddef.h>

/* One day in two-hour parts, for the panel. The request adds the customer (8
 * bytes, 0 for all) and how many days back (1). Reply: status, day YYYYMMDD
 * (4), parts with counting (2, the lowest bit is midnight to two), then for
 * each part the bytes up and down (8 each). usage only tells the date. */
enum { HOURS_VIEW=67, HOURS_REPLY=7+12*16 };
size_t hours_request(Admin *admin,sqlite3 *usage,const unsigned char *in,size_t n,
                     unsigned char *out,int64_t now,int64_t utc);
#endif
