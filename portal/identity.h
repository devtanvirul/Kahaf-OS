#ifndef KAHAF_PORTAL_IDENTITY_H
#define KAHAF_PORTAL_IDENTITY_H
#include "leases.h"

/* KNOWN means the kernel and the DHCP server agree. STRANGER means they do
 * not. UNCERTAIN means a source could not be read, so say nothing. */
enum Seen { KNOWN, STRANGER, UNCERTAIN };

/* True once an NTP source has set the clock since boot. */
bool clock_trusted(void);
/* Ask the kernel which link address answers for peer on this interface.
 * Addresses are in host byte order. */
enum Seen neighbour(unsigned interface,uint32_t peer,uint8_t mac[6]);
/* Keep only the rows that mention this address or this link address, so an
 * overlap with another device is seen as a conflict by lease_update. */
enum Seen leases_for(const char *path,uint32_t peer,const uint8_t mac[6],
                     uint32_t gateway,uint64_t now,LeaseTable *out);
#endif
