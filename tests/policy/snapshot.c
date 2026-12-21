/* Disposable records only. No network operations or live database input. */
#include "../../backend/registry.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static const char *mac[] = {
    "02:00:00:00:00:01", "02:00:00:00:00:02", "02:00:00:00:00:03",
    "02:00:00:00:00:04", "02:00:00:00:00:05", "02:00:00:00:00:06"
};
static const char *label[] = {"deny", "notice", "grace", "allow"};

static void snapshot(sqlite3 *db, int day, const char *stage, enum Access expired,
                     enum Access grace)
{
    const enum Access expected[] = {DENY, DENY, expired, grace, ALLOW, ALLOW};
    for (int i=0;i<6;i++) {
        enum Access access=DENY;
        assert(registry_access(db,mac[i],day,&access)==OK);
        assert(access==expected[i]);
        printf("%s %s %s\n",stage,mac[i],label[access]);
    }
}

int main(int argc,char **argv)
{
    sqlite3 *db=NULL;
    if (argc==3 && !strcmp(argv[2],"--reopen")) {
        assert(store_open(argv[1],false,&db)==OK);
        snapshot(db,20261221,"renewed",ALLOW,NOTICE_ONLY);
        assert(sqlite3_close(db)==SQLITE_OK);
        return 0;
    }
    assert(argc==2 && store_open(argv[1],true,&db)==OK);
    assert(registry_upgrade(db)==OK);
    for (int i=1;i<6;i++) {
        Plan p={20261231,31,5,500,0,i==1,false};
        if (i==2) { p.end=20261210; p.anchor=10; }
        if (i==3) { p.end=20261215; p.anchor=15; }
        if (i==4) p.fee=0;
        ChangeSet c={ENROLL,i,0,1,0,20261201,"Fixture","",NULL,1,p};
        assert(registry_change(db,&c)==OK);
        c=(ChangeSet){.change=ATTACH,.customer=i,.expected=1,.request=2,
                      .device=i,.day=20261201,.mac=mac[i]};
        assert(registry_change(db,&c)==OK);
    }
    snapshot(db,20261220,"initial",NOTICE_ONLY,ALLOW_GRACE);
    snapshot(db,20261221,"cutoff",NOTICE_ONLY,NOTICE_ONLY);
    Entry e;
    assert(store_latest(db,2,&e)==OK);
    assert(store_apply(db,2,e.account.revision,e.account.last_request+1,
                       20261221,PAY,500,AUTO,&e)==OK);
    assert(sqlite3_close(db)==SQLITE_OK);
    assert(store_open(argv[1],false,&db)==OK);
    snapshot(db,20261221,"renewed",ALLOW,NOTICE_ONLY);
    assert(sqlite3_close(db)==SQLITE_OK);
    return 0;
}
