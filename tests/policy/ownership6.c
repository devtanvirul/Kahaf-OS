#include "../../policy/ownership6.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    const uint8_t prefix[8]={0xfd,0x90,0,3};
    const uint8_t mac[6]={2,0,0,0,0,3};
    Binding6 rows[3]={
        {{0xfd,0x90,0,3,[15]=3},{2,0,0,0,0,3},DHCP6_RESOLVED,7,200,true},
        {{0xfd,0x90,0,3,[9]=45,[15]=4},{2,0,0,0,0,3},SLAAC_CONFIRMED,7,180,true}
    };
#define CHECK(i,t) owned6(rows,3,prefix,7,rows[i].address,mac,t)
    assert(CHECK(0,100) && CHECK(1,100));
    assert(!CHECK(1,180) && CHECK(0,180) && !CHECK(0,200));
    rows[0].confirmed=false;
    assert(!CHECK(0,150));
    rows[0].confirmed=true;
    rows[2]=rows[0];
    rows[2].station[5]=4;
    assert(!CHECK(0,150) && CHECK(1,150));
    rows[2].interface=8;
    assert(CHECK(0,150));
    rows[1].confirmed=false;
    assert(!CHECK(1,150));
    rows[1].confirmed=true;
    rows[1].address[3]=9;
    assert(!CHECK(1,150));
    rows[1].address[3]=3;
    rows[1].origin=0;
    assert(!CHECK(1,150));
    assert(!owned6(rows,257,prefix,7,rows[0].address,mac,100));
    assert(!owned6(rows,3,prefix,8,rows[0].address,mac,100));
    puts("PASS synthetic DHCPv6 and SLAAC binding checks, multiple addresses, conflicts and expiry");
}
