/* Synthetic customers in an existing private store. The last paid day is
 * yesterday, so a grace period or an expiry applies on every test day. */
#define _POSIX_C_SOURCE 200809L
#include "../../backend/registry.h"
#include <assert.h>
#include <stdio.h>
#include <time.h>

int main(int argc,char **argv)
{
    sqlite3 *db=NULL;
    struct tm t;
    time_t last=time(NULL)+21600-86400;
    assert(argc==2 && gmtime_r(&last,&t) && !store_open(argv[1],false,&db));
    int day=(t.tm_year+1900)*10000+100*(t.tm_mon+1)+t.tm_mday;
    const char *names[]={"গ্রাহক <এক>","গ্রাহক দুই","গ্রাহক তিন","গ্রাহক চার"};
    for (int i=1;i<=4;i++) {
        char mac[13];
        snprintf(mac,sizeof mac,"02AB0000000%d",i);
        ChangeSet c={.change=ENROLL,.customer=i,.day=day,.request=1,.cap=1,.name=names[i-1],
            .phone="0123456789",.plan={.end=day,.anchor=day%100,.grace=i==2 ? 0 : 5,
            .fee=i==3 ? 0 : 500+i,.blocked=false}};
        assert(!registry_change(db,&c));
        c.change=ATTACH;
        c.mac=mac;
        c.device=i;
        c.expected=1;
        c.request=2;
        assert(!registry_change(db,&c));
    }
    return sqlite3_close(db)!=SQLITE_OK;
}
