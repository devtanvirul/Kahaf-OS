#ifndef KAHAF_OWNERSHIP6_H
#define KAHAF_OWNERSHIP6_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Complete trusted records on one customer /64. The caller resolves a
 * DHCPv6 client ID and IAID to an enrolled station independently, or supplies
 * an independently confirmed station binding for SLAAC. Never derive a MAC
 * from an IPv6 interface identifier or trust a neighbor advertisement alone. */
enum Origin6 { DHCP6_RESOLVED=1, SLAAC_CONFIRMED };
typedef struct {
    uint8_t address[16], station[6];
    enum Origin6 origin;
    unsigned interface;
    uint64_t expires;
    bool confirmed;
} Binding6;

bool owned6(const Binding6 *rows,size_t count,const uint8_t prefix[8],
            unsigned interface,const uint8_t address[16],
            const uint8_t mac[6],uint64_t now);
#endif
