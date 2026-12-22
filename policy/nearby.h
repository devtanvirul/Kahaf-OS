#ifndef KAHAF_NEARBY_H
#define KAHAF_NEARBY_H
#include "../backend/admin.h"
#include <stddef.h>

/* Devices on the customer interface, from the kernel neighbour table and the
 * DHCP leases. Read only, nothing is stored. Names come from the devices
 * themselves, so they prove nothing. */
enum { NEARBY=47, NEARBY_MAX=512, NEARBY_PAGE=4, NEARBY_NAME=32 };
enum { NEARBY_ROW=6+1+4+8+NEARBY_NAME, NEARBY_REPLY=3+NEARBY_PAGE*NEARBY_ROW };
enum NearbyState { NEARBY_NOW=1, NEARBY_RECENT, NEARBY_LEASE };
typedef struct {
    unsigned char mac[6],state,address[4]; /* no IPv4 address: zeros */
    char name[NEARBY_NAME];
    int64_t age; /* seconds since the kernel last confirmed it, or -1 */
} NearbyRow;
/* Sorted by MAC. False if the kernel table cannot be read. */
bool nearby_list(const char *interface,int64_t wall,NearbyRow rows[NEARBY_MAX],size_t *count);

/* The kernel table alone, in no order. */
bool nearby_seen(const char *interface,NearbyRow rows[NEARBY_MAX],size_t *count);

/* The request holds six bytes: continue after this MAC. Reply: status, 1 if
 * the interface can be read, number of rows, then rows of MAC, state, IPv4
 * address, owner (0 is not registered) and name. Unused rows are zero. */
size_t nearby_request(const char *interface,Admin *admin,sqlite3 *db,const unsigned char *in,
                      size_t n,unsigned char *out,int64_t now,int64_t wall);
#endif
