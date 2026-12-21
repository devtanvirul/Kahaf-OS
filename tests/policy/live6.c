/* Isolated single-station test. The harness independently resolves the
 * station and observes the addresses on the two ends of the link. */
#include "../../policy/ownership6.h"
#include <arpa/inet.h>
#include <assert.h>
#include <net/if.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

int main(int argc,char **argv)
{
    assert(argc==5);
#ifdef GUEST
    unsigned link=if_nametoindex("eth0");
#else
    unsigned link=if_nametoindex("lab6");
#endif
    assert(link);
    const uint8_t mac[6]={2,0,0,0,0,3},prefix[8]={0xfd,0x90,0,3};
    uint64_t now=(uint64_t)time(NULL);
    Binding6 records[2]={0};
    for (int i=0;i<2;i++) {
        Binding6 *b=&records[i];
        assert(inet_pton(AF_INET6,argv[1+2*i],b->address)==1);
        b->interface=link;
        b->origin=i?SLAAC_CONFIRMED:DHCP6_RESOLVED;
        memcpy(b->station,mac,6);
        b->confirmed=true;
        b->expires=strtoull(argv[2+2*i],NULL,10);
        assert(owned6(records,2,prefix,link,b->address,mac,now));
        assert(!owned6(records,2,prefix,link,b->address,mac,b->expires));
        assert(!owned6(records,2,prefix,link+1,b->address,mac,now));
        const uint8_t other[6]={2,0,0,0,0,4};
        assert(!owned6(records,2,prefix,link,b->address,other,now));
        b->confirmed=false;
        assert(!owned6(records,2,prefix,link,b->address,mac,now));
        b->confirmed=true;
    }
    assert(memcmp(records[0].address,records[1].address,16));
    puts("PASS live DHCPv6 and SLAAC addresses, interface, expiry and missing confirmation");
}
