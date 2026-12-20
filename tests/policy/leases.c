#define _POSIX_C_SOURCE 200809L
#include "../../policy/leases.h"
#include <assert.h>
#include <string.h>
#define A "200 02:00:00:00:00:0a 10.90.3.2 a *\n"
#define B "201 02:00:00:00:00:0b 10.90.3.3 b *\n"
#define C "202 02:00:00:00:00:0c 10.90.3.4 c *\n"
#define MOVE "250 02:00:00:00:00:0A 10.90.3.3 * *\n"
#define GW 0x0a5a0301u

static LeaseTable table;
static enum LeaseResult apply(const char *s, uint64_t revision, uint64_t now)
{
    FILE *f=tmpfile();
    assert(f && fputs(s,f)>=0);
    rewind(f);
    enum LeaseResult rc=lease_update(&table,f,GW,revision,now);
    fclose(f);
    return rc;
}
int main(void)
{
    uint8_t a[]={2,0,0,0,0,10},b[]={2,0,0,0,0,11},c[]={2,0,0,0,0,12};
    assert(apply(A B C,1,100)==LEASE_OK);
    assert(lease_lookup(&table,a,100)->address==GW+1);
    assert(apply(A MOVE B C,2,102)==LEASE_OK);
    assert(!lease_lookup(&table,a,102) && !lease_lookup(&table,b,102));
    assert(lease_lookup(&table,c,102));
    assert(apply(MOVE C,4,110)==LEASE_OK);
    assert(apply(A B C,3,111)==LEASE_STALE && apply("",4,111)==LEASE_STALE);
    assert(lease_lookup(&table,a,111)->address==GW+2 && !lease_lookup(&table,b,111));
    assert(apply(A A C,5,112)==LEASE_OK && !lease_lookup(&table,a,112));
    assert(apply(A C,6,109)==LEASE_INVALID && !table.count);
    assert(apply("",7,115)==LEASE_OK && !table.count);
    assert(apply(A MOVE,8,200)==LEASE_OK && lease_lookup(&table,a,200)->address==GW+2);
    const char *invalid[]={
        "201 02:00:00:00:00:0a 10.90.3.3 * *",
        "201 02:00:00:00:00:0a 10.90.4.3 * *\n",
        "201 02:00:00:00:00:0a 10.90.3.1 * *\n",
        "201 01:00:00:00:00:0a 10.90.3.3 * *\n",
        "201 00:00:00:00:00:00 10.90.3.3 * *\n",
        "18446744073709551616 02:00:00:00:00:0a 10.90.3.2 * *\n",
        "0 02:00:00:00:00:0a 10.90.3.2 * *\n",
        C "bad row\n"
    };
    for (size_t i=0;i<sizeof invalid/sizeof *invalid;i++) {
        assert(apply(invalid[i],table.revision+1,200)==LEASE_INVALID && !table.count);
    }
    FILE *f=tmpfile();
    assert(f);
    for (int i=0;i<=LEASE_LIMIT;i++) assert(fputs(C,f)>=0);
    rewind(f);
    assert(lease_update(&table,f,GW,50,200)==LEASE_INVALID && !table.count);
    fclose(f);
    assert(apply(C,51,200)==LEASE_OK && lease_lookup(&table,c,200));
    assert(lease_update(&table,NULL,GW,52,200)==LEASE_INVALID && !table.count);
    assert(apply(C,53,200)==LEASE_OK && lease_lookup(&table,c,201));
    assert(!lease_lookup(&table,c,202) && !lease_lookup(&table,c,201));
    assert(!table.count && apply(C,54,201)==LEASE_INVALID);
    char longline[1100];
    memset(longline,'a',sizeof longline);
    longline[sizeof longline-2]='\n';
    longline[sizeof longline-1]=0;
    assert(apply(longline,55,203)==LEASE_INVALID && !table.count);
    puts("PASS IPv4 lease conflict, expiry, handoff, replay, rollback, bounds and invalidation");
}
