/* Synthetic customers in an existing private store. The last paid day is
 * yesterday, so a grace period or an expiry applies on every test day.
 * store DB [pay|expire|block|open|register|late|share OWNER] */
#define _POSIX_C_SOURCE 200809L
#include "../../backend/registry.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static void enroll(sqlite3 *db,int id,const char *name,Plan plan)
{
    char mac[13];
    snprintf(mac,sizeof mac,"02AB0000000%d",id);
    ChangeSet c={.change=ENROLL,.customer=id,.day=plan.end,.request=1,.cap=1,.name=name,.phone="0123456789",.plan=plan};
    assert(!registry_change(db,&c));
    c.change=ATTACH;
    c.mac=mac;
    c.device=id;
    c.expected=1;
    c.request=2;
    assert(!registry_change(db,&c));
}

int main(int argc,char **argv)
{
    sqlite3 *db=NULL;
    struct tm t;
    time_t last=time(NULL)+21600-(argc==2 ? 86400 : 0);
    assert((argc==2 || argc==4) && gmtime_r(&last,&t) && !store_open(argv[1],false,&db));
    int day=(t.tm_year+1900)*10000+100*(t.tm_mon+1)+t.tm_mday;
    if (argc==4 && !strcmp(argv[2],"register")) {
        enroll(db,atoi(argv[3]),"নতুন গ্রাহক",(Plan){.end=day,.anchor=day%100});
        return sqlite3_close(db)!=SQLITE_OK;
    }
    if (argc==4 && !strcmp(argv[2],"share")) { /* Free, with room for two devices and none yet. */
        ChangeSet c={.change=ENROLL,.customer=atoi(argv[3]),.day=day,.request=1,.cap=2,.name="মেহমান ঘর",.phone="",
            .plan={.end=day,.anchor=day%100}};
        assert(!registry_change(db,&c));
        return sqlite3_close(db)!=SQLITE_OK;
    }
    if (argc==4 && !strcmp(argv[2],"late")) { /* The first day of the grace period. */
        last-=86400;
        assert(gmtime_r(&last,&t));
        day=(t.tm_year+1900)*10000+100*(t.tm_mon+1)+t.tm_mday;
        enroll(db,atoi(argv[3]),"দেরি",(Plan){.end=day,.anchor=day%100,.grace=5,.fee=500});
        return sqlite3_close(db)!=SQLITE_OK;
    }
    if (argc==4) {
        uint64_t owner=(uint64_t)atoi(argv[3]);
        Entry e={0};
        assert(!store_latest(db,owner,&e));
        uint64_t rev=e.account.revision,request=e.account.last_request+1;
        assert(!(!strcmp(argv[2],"pay") ? store_apply(db,owner,rev,request,day,PAY,e.account.plan.fee,AUTO,&e) :
            store_policy(db,owner,rev,request,day,!strcmp(argv[2],"block"),!strcmp(argv[2],"expire"))));
        return sqlite3_close(db)!=SQLITE_OK;
    }
    const char *names[]={"গ্রাহক <এক>","গ্রাহক দুই","গ্রাহক তিন","গ্রাহক চার"};
    for (int i=1;i<=4;i++) enroll(db,i,names[i-1],(Plan){.end=day,.anchor=day%100,.grace=i==2 ? 0 : 5,
        .fee=i==3 ? 0 : 500+i,.blocked=false});
    return sqlite3_close(db)!=SQLITE_OK;
}
