/* QEMU fixture only. Read a complete, privately staged snapshot on stdin. */
#include "../../policy/leases.h"
#include <inttypes.h>
#include <time.h>

int main(void)
{
    LeaseTable table={0};
    time_t now=time(NULL);
    if (now<=0 || lease_update(&table,stdin,0x0a5a0301u,1,(uint64_t)now)!=LEASE_OK)
        return 1;
    for (size_t i=0;i<table.count;i++) {
        const uint8_t *m=table.items[i].mac;
        const Lease *l=lease_lookup(&table,m,(uint64_t)now);
        if (!l) continue;
        uint64_t ttl=l->expires-(uint64_t)now;
        printf("%02x:%02x:%02x:%02x:%02x:%02x 10.90.3.%u %" PRIu64 "\n",
               m[0],m[1],m[2],m[3],m[4],m[5],l->address&255u,ttl>300?300:ttl);
    }
    return fflush(stdout)!=0;
}
