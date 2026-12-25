#include "../backend/admin.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv)
{
    assert(argc==2);
    sqlite3 *db=NULL;
    assert(!store_open(argv[1],true,&db));
    assert(!registry_upgrade(db));
    ChangeSet c={ENROLL,1,0,1,0,20260101,"Test one","",NULL,2,{20260131,31,5,500,0,false,false}};
    assert(!registry_change(db,&c));
    c.customer=2;
    assert(!registry_change(db,&c));
    c.customer=3;
    assert(!registry_change(db,&c));
    c=(ChangeSet){.change=RETIRE,.customer=2,.request=2,.expected=1,.day=20260101};
    assert(!registry_change(db,&c));
    c.change=ATTACH;
    c.customer=1;
    c.mac="020000000001";
    c.device=11;
    assert(!registry_change(db,&c));
    assert(!sqlite3_exec(db,"PRAGMA query_only=ON",NULL,NULL,NULL));

    Admin a={0};
    Verifier v;
    Ticket t={0}, bad, old;
    Binding b={0};
    CustomerView row={0};
    const char *pw="fixture only for host tests";
    assert(admin_provision("short",&v)==BAD_INPUT);
    assert(!admin_provision("258013",&v) && !admin_login(&a,&v,"258013",0,&t));
    a=(Admin){0};
    t=(Ticket){0};
    assert(!admin_provision(pw,&v));
    assert(admin_next_customer(&a,&t,1,db,0,&row)==FORBIDDEN);
    assert(admin_login(&a,&v,"wrong fixture password",2,&bad)==FORBIDDEN);
    for (int i=0;i<4;i++) assert(admin_login(&a,&v,"",2,&bad)==FORBIDDEN);
    assert(admin_login(&a,&v,pw,61,&t)==THROTTLED);
    assert(!admin_login(&a,&v,pw,62,&t));
    assert(!admin_next_customer(&a,&t,62,db,0,&row));
    assert(row.profile.id==1 && row.account.plan.fee==500);
    assert(!admin_next_customer(&a,&t,62,db,1,&row) && row.account.id==3);
    assert(admin_next_customer(&a,&t,62,db,3,&row)==MISSING && !row.profile.id);
    assert(!admin_next_device(&a,&t,62,db,1,0,&b) && b.id==11);
    assert(admin_next_device(&a,&t,62,db,3,0,&b)==MISSING && !b.id);
    Entry entry;
    assert(!admin_billing_entry(&a,&t,62,db,1,0,&entry) && entry.account.id==1);
    assert(admin_billing_entry(&a,&t,62,db,2,0,&entry)==MISSING && !entry.account.id);
    assert(admin_billing_entry(&a,&t,62,db,3,2,&entry)==MISSING && !entry.account.id);
    bad=t;
    bad.csrf[0]^=1;
    assert(admin_billing_entry(&a,&bad,62,db,1,0,&entry)==FORBIDDEN);
    assert(admin_logout(&a,&bad,62)==FORBIDDEN);
    assert(admin_next_device(&a,&bad,62,db,1,0,&b)==FORBIDDEN);
    bad=t;
    bad.session[31]^=1;
    assert(admin_next_customer(&a,&bad,62,db,0,&row)==FORBIDDEN && !row.profile.id);
    old=t;
    assert(!admin_login(&a,&v,pw,63,&t));
    assert(admin_next_customer(&a,&old,63,db,0,&row)==FORBIDDEN);
    /* An hour without a request ends it. Foreign requests do not count. */
    assert(!admin_next_customer(&a,&t,3662,db,0,&row));
    assert(admin_next_customer(&a,&old,7200,db,0,&row)==FORBIDDEN);
    assert(!admin_next_customer(&a,&t,7261,db,0,&row));
    assert(admin_next_customer(&a,&t,10861,db,0,&row)==FORBIDDEN && !row.profile.id);
    /* Use postpones the end, but never beyond 12 hours. */
    assert(!admin_login(&a,&v,pw,20000,&t));
    for (int64_t now=20000;now<63200;now+=3000) assert(!admin_next_customer(&a,&t,now,db,0,&row));
    assert(!admin_next_customer(&a,&t,63199,db,0,&row));
    assert(admin_next_customer(&a,&t,63200,db,0,&row)==FORBIDDEN);
    assert(!admin_login(&a,&v,pw,63210,&t));
    assert(admin_next_device(&a,&t,63209,db,1,0,&b)==FORBIDDEN);
    assert(admin_next_device(&a,&t,63210,db,1,0,&b)==FORBIDDEN);
    /* Every further five wrong passwords double the pause, up to 16 minutes. */
    int64_t at=70000;
    for (int round=0;round<7;round++) {
        int64_t pause=60LL<<(round<4 ? round : 4);
        for (int i=0;i<5;i++) assert(admin_login(&a,&v,"",at,&bad)==FORBIDDEN);
        assert(admin_login(&a,&v,pw,at+pause-1,&bad)==THROTTLED);
        at+=pause;
    }
    assert(!admin_login(&a,&v,pw,at,&t));
    for (int i=0;i<5;i++) assert(admin_login(&a,&v,"",at,&bad)==FORBIDDEN);
    assert(!admin_login(&a,&v,pw,at+60,&t));
    /* A device that stays signed in. It outlives a restart and a pause, not
     * its 30 days, a new password, a change or a clock from before. */
    const int64_t wall=1798200000, month=30*86400;
    Stay stay,other;
    Admin again={0};
    Verifier renewed;
    assert(!admin_stay(&v,wall,&stay) && !admin_stay(&v,wall,&other) && memcmp(&stay,&other,sizeof stay));
    assert(admin_stay(&v,-1,&other)==BAD_INPUT);
    for (int i=0;i<5;i++) assert(admin_login(&again,&v,"",1,&bad)==FORBIDDEN);
    assert(admin_login(&again,&v,pw,1,&bad)==THROTTLED);
    assert(!admin_resume(&again,&v,&stay,1,wall,&old) && !admin_next_customer(&again,&old,1,db,0,&row));
    assert(admin_login(&again,&v,pw,1,&bad)==THROTTLED);
    assert(!admin_resume(&again,&v,&stay,2,wall+month-1,&bad) && memcmp(&old,&bad,sizeof old));
    assert(admin_next_customer(&again,&old,2,db,0,&row)==FORBIDDEN && !admin_next_customer(&again,&bad,2,db,0,&row));
    assert(admin_resume(&again,&v,&stay,3,wall+month,&old)==FORBIDDEN);
    assert(admin_resume(&again,&v,&stay,3,wall-1,&old)==FORBIDDEN);
    for (size_t i=0;i<sizeof stay;i++) {
        other=stay;
        ((unsigned char *)&other)[i]^=1;
        assert(admin_resume(&again,&v,&other,3,wall,&old)==FORBIDDEN);
    }
    assert(!admin_next_customer(&again,&bad,3,db,0,&row)); /* A refusal ends nothing. */
    assert(!admin_provision(pw,&renewed) && admin_resume(&again,&renewed,&stay,4,wall,&old)==FORBIDDEN);
    const int64_t now=at+60;
    Admin restarted={0};
    assert(admin_next_customer(&restarted,&t,now,db,0,&row)==FORBIDDEN);
    assert(!sqlite3_exec(db,"PRAGMA query_only=OFF; DROP TABLE audit; ALTER TABLE customer RENAME TO unavailable",NULL,NULL,NULL));
    assert(admin_next_customer(&a,&t,now,db,0,&row)==DB_ERROR && !row.profile.id);
    assert(admin_billing_entry(&a,&t,now,db,1,0,&entry)==DB_ERROR && !entry.account.id);
    assert(sqlite3_get_autocommit(db));
    assert(!admin_logout(&a,&t,now));
    assert(admin_next_customer(&a,&t,now,db,0,&row)==FORBIDDEN);
    assert(!sqlite3_close(db));
    puts("Admin authentication, throttling, rotation, expiry, private reads and failures passed");
}
