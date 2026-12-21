#define _POSIX_C_SOURCE 200809L
#include "../../policy/portal_settings.h"
#include <assert.h>
#include <time.h>

int main(void)
{
    sqlite3 *db=NULL;
    time_t now=time(NULL),last=now+21600-86400;
    struct tm t;
    assert(gmtime_r(&last,&t));
    int day=(t.tm_year+1900)*10000+100*(t.tm_mon+1)+t.tm_mday;
#ifdef PORTAL_DELIVERY_TEST
    assert(!store_open("portal-lab.db",false,&db) && !portal_init(db));
    const int base=81000, count=2;
    const char *prefix="02CD";
#else
    const int base=0, count=3;
    const char *prefix="02AB";
    assert(!store_open("portal-lab.db",true,&db) && !registry_upgrade(db) && !portal_init(db));
    PortalSettings settings={.revision=1,.data="পরীক্ষা নেট\037+৮৮০ ১৭০০ ০০০০০০\037{bill} · {date}\037"
        "বিল স্মরণিকা\037{name}\nবিল দিন <এখানে>\037ইন্টারনেটের মেয়াদ শেষ\037মেয়াদ শেষ {date}\0370"};
    assert(!portal_settings_save(db,&settings));
#endif
    FILE *f=fopen("portal.leases","wx");
    assert(f);
    for (int i=1;i<=count;i++) {
        ChangeSet c={.change=ENROLL,.customer=base+i,.day=day,.request=1,.cap=1,
            .name=i==1 ? "গ্রাহক এক" : "গ্রাহক দুই",.phone="0123456789",
            .plan={day,day%100,5,i==3 ? 0 : 500,0,false,i==2}};
        assert(!registry_change(db,&c));
        char mac[13];
        snprintf(mac,sizeof mac,"%s0000000%d",prefix,i);
        c.change=ATTACH;
        c.mac=mac;
        c.device=base+i;
        c.expected=1;
        c.request=2;
        assert(!registry_change(db,&c));
        fprintf(f,"%lld 02:%.2s:00:00:00:0%d 192.0.2.%d * *\n",(long long)now+1800,prefix+2,i,i+1);
    }
    assert(!fclose(f) && !sqlite3_close(db));
}
