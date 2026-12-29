#ifndef KAHAF_NEARBY_H
#define KAHAF_NEARBY_H
#include "../backend/admin.h"
#include <stddef.h>

/* Devices on one network of the router, from the kernel neighbour table and the
 * DHCP leases. Read only, nothing is stored. Names come from the devices
 * themselves, so they prove nothing. */
enum { NEARBY=47, NEARBY_OTHER=97, NEARBY_MAX=512, NEARBY_PAGE=24, NEARBY_NAME=32, NEARBY_PORT=15 };
enum { NEARBY_ROW=6+1+4+8+NEARBY_NAME+1+NEARBY_PORT, NEARBY_REPLY=3+NEARBY_PAGE*NEARBY_ROW };
/* The first byte of NEARBY_OTHER: the owner's own network or the visitors. */
enum { NEARBY_HOME=1, NEARBY_GUEST };
enum NearbyState { NEARBY_NOW=1, NEARBY_RECENT, NEARBY_LEASE };
enum NearbyVia { NEARBY_CABLE=1, NEARBY_WIFI };
typedef struct {
    unsigned char mac[6],state,address[4]; /* no IPv4 address: zeros */
    unsigned char via; /* 0 while the bridge does not know the device */
    char name[NEARBY_NAME],port[NEARBY_PORT+1];
    int64_t age; /* seconds since the kernel last confirmed it, or -1 */
} NearbyRow;
/* Sorted by MAC. False if the kernel table cannot be read. */
bool nearby_list(const char *interface,int64_t wall,NearbyRow rows[NEARBY_MAX],size_t *count);

/* The kernel table alone, in no order. */
bool nearby_seen(const char *interface,NearbyRow rows[NEARBY_MAX],size_t *count);

/* NEARBY reads the customer interface. The request holds six bytes: continue
 * after this MAC. NEARBY_OTHER has the network in front of them. Reply: status, 1 if
 * the interface can be read, number of rows, then rows of MAC, state, IPv4
 * address, owner (0 is not registered), name, connection and port. Unused rows
 * are zero. A device behind another access point has that point's port. */
size_t nearby_request(const char *customer,const char *home,Admin *admin,sqlite3 *db,
                      const unsigned char *in,size_t n,unsigned char *out,int64_t now,int64_t wall);
#endif
