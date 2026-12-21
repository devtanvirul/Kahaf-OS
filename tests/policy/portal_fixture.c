#define _POSIX_C_SOURCE 200809L
#include "../../policy/portal.h"
#include <assert.h>
#include <time.h>

int main(void)
{
    sqlite3 *db=NULL;
    time_t now=time(NULL),last=now+21600-86400;
    struct tm t;
    assert(gmtime_r(&last,&t));
    int day=(t.tm_year+1900)*10000+100*(t.tm_mon+1)+t.tm_mday;
    assert(!store_open("portal-lab.db",true,&db) && !registry_upgrade(db) && !portal_init(db));
    FILE *f=fopen("portal.leases","wx");
    assert(f);
    for (int i=1;i<=3;i++) {
        ChangeSet c={.change=ENROLL,.customer=i,.day=day,.request=1,.cap=1,
            .name=i==1 ? "গ্রাহক এক" : "গ্রাহক দুই",.phone="0123456789",
            .plan={day,day%100,5,i==3 ? 0 : 500,0,false,i==2}};
        assert(!registry_change(db,&c));
        char mac[13];
        snprintf(mac,sizeof mac,"02AB0000000%d",i);
        c.change=ATTACH;
        c.mac=mac;
        c.device=i;
        c.expected=1;
        c.request=2;
        assert(!registry_change(db,&c));
        fprintf(f,"%lld 02:ab:00:00:00:0%d 192.0.2.%d * *\n",(long long)now+1800,i,i+1);
    }
    assert(!fclose(f) && !sqlite3_close(db));
}
