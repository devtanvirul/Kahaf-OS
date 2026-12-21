#include "../../policy/monitor.h"
#include <assert.h>

int main(void)
{
    LeaseMonitor m={0};
    FILE *f=tmpfile();
    assert(f && fputs("220 02:00:00:00:00:01 10.90.3.2 * *\n",f)>=0);
#define READ(gen,pid,live,clock,ok) (rewind(f),monitor_read(&m,f,0x0a5a0301u,gen,pid,live,clock,ok))
    assert(READ(1,11,true,100,false)==LEASE_INVALID && !m.table.count);
    assert(READ(1,11,true,101,true)==LEASE_OK && m.table.count==1);
    assert(READ(1,11,true,99,true)==LEASE_INVALID && !m.table.count);
    assert(READ(1,11,true,102,true)==LEASE_OK && m.table.count==1);
    assert(READ(1,11,false,103,true)==LEASE_INVALID && !m.table.count);
    assert(READ(1,11,true,104,true)==LEASE_STALE && !m.table.count);
    assert(READ(2,12,true,105,true)==LEASE_OK && m.table.count==1);
    assert(READ(1,11,true,106,true)==LEASE_STALE && !m.table.count);
    assert(READ(2,12,true,107,true)==LEASE_OK && m.table.count==1);
    assert(READ(2,13,true,108,true)==LEASE_INVALID && !m.table.count);
    assert(READ(2,12,true,109,true)==LEASE_STALE && !m.table.count);
    assert(READ(3,14,true,219,true)==LEASE_OK && m.table.count==1);
    assert(READ(3,14,true,220,true)==LEASE_OK && !m.table.count);
    fclose(f);
    puts("PASS monitor generation, producer loss, replay, clock and expiry");
}
