#ifndef KAHAF_PORTAL_IDENTITY_H
#define KAHAF_PORTAL_IDENTITY_H
#include "leases.h"

/* KNOWN means the kernel names the device and the DHCP server does not object.
 * STRANGER means it does, or the kernel does not know the address. UNCERTAIN
 * means a source could not be read, so say nothing. */
enum Seen { KNOWN, STRANGER, UNCERTAIN };

/* True once an NTP source has set the clock since boot. */
bool clock_trusted(void);
/* Ask the kernel which link address answers for peer on this interface.
 * Addresses are in host byte order. */
enum Seen neighbour(unsigned interface,uint32_t peer,uint8_t mac[6]);
/* The binding of this address and this link address for portal_resolve, unless
 * the address is leased to another device now. */
enum Seen leases_for(const char *path,uint32_t peer,const uint8_t mac[6],
                     uint64_t now,LeaseTable *out);
#endif
