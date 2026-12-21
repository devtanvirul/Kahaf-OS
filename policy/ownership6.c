#include "ownership6.h"
#include <string.h>

bool owned6(const Binding6 *rows,size_t count,const uint8_t prefix[8],
            unsigned interface,const uint8_t address[16],
            const uint8_t mac[6],uint64_t now)
{
    if (!rows || !prefix || !address || !mac || !interface || !now ||
        count>256 || memcmp(prefix,address,8) ||
        ((address[0]&0xe0)!=0x20 && (address[0]&0xfe)!=0xfc) ||
        !memcmp(address+8,(uint8_t[8]){0},8) ||
        (mac[0]&1) || !memcmp(mac,(uint8_t[6]){0},6)) return false;
    bool found=false;
    for (size_t i=0;i<count;i++) {
        const Binding6 *r=&rows[i];
        if (r->interface!=interface || r->expires<=now ||
            memcmp(r->address,address,16)) continue;
        if (!r->confirmed || memcmp(mac,r->station,6) ||
            (r->origin!=DHCP6_RESOLVED && r->origin!=SLAAC_CONFIRMED))
            return false;
        found=true;
    }
    return found;
}
