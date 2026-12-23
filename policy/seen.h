#ifndef KAHAF_SEEN_H
#define KAHAF_SEEN_H
#include "../backend/admin.h"
#include "nearby.h"

/* When the router last reached a device. Kept in memory only, so it starts
 * again with the service and never wears the flash. */
enum { SEEN=62, SEEN_MAX=1024, SEEN_EVERY=60, SEEN_PAGE=48, SEEN_ROW=6+8+4+4, SEEN_REPLY=3+SEEN_PAGE*SEEN_ROW };
typedef struct {
    struct { unsigned char mac[6]; int64_t at; } rows[SEEN_MAX];
    size_t count;
    int64_t polled;
} SeenList;

/* Reads the kernel table, at most every SEEN_EVERY boot-time seconds. */
void seen_poll(SeenList *list,const char *interface,int64_t boot);
/* Registered devices in the order of their MAC. The request holds six bytes:
 * continue after this MAC. Reply: status, 1 if the interface can be read,
 * number of rows, then rows of MAC, owner (8), seconds since the device was
 * seen (4, all ones when unknown), and the last day with data usage within 92
 * days (4, zero when unknown). usage may be NULL. */
size_t seen_request(SeenList *list,const char *interface,Admin *admin,sqlite3 *db,sqlite3 *usage,
                    const unsigned char *in,size_t n,unsigned char *out,int64_t now,int64_t boot,int today);
#endif
