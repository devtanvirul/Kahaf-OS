#ifndef KAHAF_PREVIEW_H
#define KAHAF_PREVIEW_H
#include "../backend/admin.h"
#include <stddef.h>

/* What one customer sees on the portal today, for the signed-in owner. Request
 * body: customer (8), offset (2). Reply: zero, kind, page size (2), a mark of
 * this page (4) and up to PREVIEW_PART bytes from the offset. The mark changes
 * with the page, so parts of two pages are never joined. Reads only: it shows
 * no acknowledgment form and records no notice as seen. */
enum { PREVIEW=57, PREVIEW_PART=1600, PREVIEW_REPLY=8+PREVIEW_PART };
enum PreviewKind { PREVIEW_OPEN, PREVIEW_PAGE, PREVIEW_NO_DEVICE, PREVIEW_BLOCKED, PREVIEW_CLOCK };
size_t preview_request(Admin *admin,sqlite3 *db,const unsigned char *in,size_t n,unsigned char *out,
                       int64_t now,int today);
#endif
