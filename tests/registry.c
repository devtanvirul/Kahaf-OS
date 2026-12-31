#include "../backend/registry.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>
#include <sys/wait.h>
#include <unistd.h>

static const char *path;
static const int today=20260228;
static const char *one="02:aB:cd:00:00:01", *two="02ABCD000002", *three="02-AB-CD-00-00-03";
static sqlite3 *open_db(void)
{
    sqlite3 *db=NULL;
    assert(!store_open(path,false,&db));
    return db;
}
static int scalar(sqlite3 *db, const char *sql)
{
    sqlite3_stmt *s=NULL;
    assert(!sqlite3_prepare_v2(db,sql,-1,&s,NULL));
    assert(sqlite3_step(s)==SQLITE_ROW);
    int v=sqlite3_column_int64(s,0);
    assert(!sqlite3_finalize(s));
    return v;
}
static enum Access decision(sqlite3 *db, const char *mac, int day)
{
    enum Access result=DENY;
    assert(!registry_access(db,mac,day,&result));
    return result;
}
static ChangeSet cmd(enum Change op,int id,int version,int device,const char *mac)
{
    return (ChangeSet){op,id,version,version+1,device,today,"তানভীর's","01700",mac,2,
                       {20260228,28,5,500,0,false,false}};
}
static int apply(sqlite3 *db, ChangeSet c) { return registry_change(db,&c); }
static int reject(void *p) { (void)p; return 1; }

static void race(void)
{
    pid_t child[2];
    for (int i=0;i<2;i++) {
        child[i]=fork();
        assert(child[i]>=0);
        if (!child[i]) {
            sqlite3 *db=open_db();
            ChangeSet c=cmd(ATTACH,3,1,90+i,i ? one : two);
            c.request+=i;
            int rc=apply(db,c);
            assert(!sqlite3_close(db));
            _exit(!rc ? 0 : rc==STALE || rc==REPLAY ? 1 : 2);
        }
    }
    int wins=0;
    for (int i=0;i<2;i++) {
        int s;
        assert(waitpid(child[i],&s,0)==child[i] && WIFEXITED(s) && WEXITSTATUS(s)<2);
        wins+=!WEXITSTATUS(s);
    }
    assert(wins==1);
}

int main(int argc,char **argv)
{
    assert(argc==2);
    path=argv[1];
    sqlite3 *db=NULL;
    Entry e;
    assert(!store_open(path,true,&db));
    assert(!store_create(db,1,(Plan){20260131,31,5,500,0,false,false}));
    assert(!store_apply(db,1,0,1,20260131,PAY,550,AUTO,&e));
    sqlite3_commit_hook(db,reject,NULL);
    assert(registry_upgrade(db)==DB_ERROR);
    assert(!sqlite3_close(db));
    db=open_db();
    assert(scalar(db,"PRAGMA user_version")==1);
    assert(!store_latest(db,1,&e) && e.account.plan.credit==50);
    assert(!registry_upgrade(db) && !registry_upgrade(db));
    assert(scalar(db,"PRAGMA user_version")==2);
    assert(!store_schedule(db,0,0,20261231,2,30,5));
    assert(!store_latest(db,1,&e) && e.account.bill_day==30 && e.account.grace_day==5);
    assert(!store_latest(db,1,&e) && e.account.monthly_only);
    assert(store_tariff_save(db,1,0,20261231,1)==STALE);
    assert(!store_tariff_save(db,1,1,20261231,1));
    assert(!store_latest(db,1,&e) && !e.account.monthly_only);
    assert(!store_tariff_save(db,1,2,20261231,0));
    assert(!store_tariff_save(db,0,3,20261231,1));
    assert(!store_apply(db,1,1,2,20260131,CORRECT,600,AUTO,&e) && e.account.plan.credit==100);
    assert(!apply(db,cmd(EDIT,1,0,0,NULL)));
    assert(scalar(db,"SELECT count(*) FROM customer WHERE name='তানভীর''s' AND phone='01700'")==1);
    assert(!apply(db,cmd(ATTACH,1,1,11,one)));
    assert(apply(db,cmd(ATTACH,1,1,11,one))==REPLAY);
    assert(!apply(db,cmd(ATTACH,1,2,12,two)));
    assert(apply(db,cmd(ATTACH,1,3,13,three))==DEVICE_LIMIT);
    ChangeSet c=cmd(EDIT,1,3,0,NULL);
    c.cap=1;
    assert(apply(db,c)==DEVICE_LIMIT);
    c.expected=2;
    assert(apply(db,c)==STALE);
    c.expected=3;
    c.day--;
    assert(apply(db,c)==CLOCK_BACK);
    assert(decision(db,one,today)==ALLOW && decision(db,two,20260305)==ALLOW_GRACE);
    assert(decision(db,one,20260306)==NOTICE_ONLY && decision(db,three,today)==DENY);
    enum Access a=ALLOW;
    assert(registry_access(db,one,20260227,&a)==CLOCK_BACK && a==DENY);
    const char *bad[]={"000000000000","FF:FF:FF:FF:FF:FF","010000000001","02:AA-00:00:00:00","02x","02GG00000000"};
    for (unsigned i=0;i<sizeof(bad)/sizeof(*bad);i++)
        assert(apply(db,cmd(REPLACE_MAC,1,3,11,bad[i]))==BAD_INPUT);
    c=cmd(ENROLL,2,0,0,NULL);
    c.plan.fee=0;
    assert(!apply(db,c) && apply(db,c)==EXISTS);
    assert(apply(db,cmd(ATTACH,2,1,21,"02-AB-CD-00-00-01"))==EXISTS);
    assert(apply(db,cmd(DETACH,2,1,11,NULL))==MISSING);
    assert(apply(db,cmd(REPLACE_MAC,1,3,11,two))==EXISTS);
    assert(apply(db,cmd(REPLACE_MAC,1,3,11,one))==BAD_INPUT);
    sqlite3_commit_hook(db,reject,NULL);
    assert(apply(db,cmd(REPLACE_MAC,1,3,11,three))==DB_ERROR);
    assert(!sqlite3_close(db));
    db=open_db();
    assert(decision(db,one,today)==ALLOW && decision(db,three,today)==DENY);
    assert(!apply(db,cmd(REPLACE_MAC,1,3,11,three)));
    assert(!sqlite3_close(db));
    db=open_db();
    assert(decision(db,one,today)==DENY && decision(db,three,today)==ALLOW);
    assert(scalar(db,"SELECT count(*) FROM audit WHERE owner=1 AND device_id=11 "
                     "AND old_mac='02ABCD000001' AND new_mac='02ABCD000003'")==1);
    assert(!store_latest(db,1,&e) && e.account.revision==2 && e.account.plan.credit==100);
    Profile p;
    Binding b;
    assert(!registry_profile(db,1,&p) && p.version==4 && p.request==4 &&
           !strcmp(p.name,"তানভীর's") && !strcmp(p.phone,"01700") && p.count==2 && p.cap==2);
    assert(!registry_next_device(db,1,0,&b) && b.id==11 && !strcmp(b.mac,"02ABCD000003"));
    assert(!registry_next_device(db,1,b.id,&b) && b.id==12);
    assert(registry_next_device(db,1,b.id,&b)==MISSING);
    assert(store_policy(db,1,1,3,today,false,true)==STALE);
    assert(!store_policy(db,1,2,3,today,false,true));
    assert(store_policy(db,1,2,3,today,false,true)==REPLAY);
    assert(decision(db,three,today)==NOTICE_ONLY);
    assert(!store_apply(db,1,3,4,today,PAY,400,AUTO,&e));
    assert(decision(db,three,today)==ALLOW);
    assert(!store_policy(db,1,4,5,today,true,false));
    assert(!store_apply(db,1,5,6,today,PAY,500,AUTO,&e));
    assert(decision(db,two,today)==DENY);
    assert(!store_policy(db,1,6,7,today,false,false));
    assert(!apply(db,cmd(DETACH,1,4,12,NULL)));
    assert(decision(db,two,today)==DENY);
    assert(!apply(db,cmd(ATTACH,2,1,21,one)));
    assert(decision(db,one,20280101)==ALLOW);
    assert(!apply(db,cmd(RETIRE,2,2,0,NULL)));
    assert(decision(db,one,today)==DENY);
    assert(apply(db,cmd(ATTACH,2,3,22,two))==MISSING);
    assert(!apply(db,cmd(RETIRE,1,5,0,NULL)));
    assert(registry_profile(db,1,&p)==MISSING);
    assert(registry_next_device(db,1,0,&b)==MISSING);
    assert(store_apply(db,1,7,8,today,PAY,500,AUTO,&e)==DB_ERROR);
    assert(!store_latest(db,1,&e) && e.account.revision==7);
    assert(!apply(db,cmd(ENROLL,3,0,0,NULL)));
    assert(!apply(db,cmd(ENROLL,4,0,0,NULL)));
    Plan next={20261230,30,6,150,0,false,false};
    PlanEdit batch[]={{3,1,0,next,4,2},{4,1,8,next,4,1}};
    assert(store_batch(db,batch,2,today)==STALE);
    assert(!store_latest(db,3,&e) && !e.account.revision);
    Tariff rule;
    assert(!store_tariff(db,3,&rule) && !rule.mode && rule.seq==4);
    batch[1].revision=0;
    assert(!store_batch(db,batch,2,today));
    assert(!store_tariff(db,3,&rule) && rule.mode==2 && rule.seq==6);
    assert(!store_tariff(db,4,&rule) && rule.mode==1);
    assert(!store_latest(db,3,&e) && e.account.revision==1 && e.account.plan.end==20261230);
    assert(scalar(db,"SELECT count(*) FROM plan_batch WHERE batch=1")==2);
    assert(store_batch(db,batch,2,today)==STALE);
    assert(!sqlite3_close(db));
    race();
    db=open_db();
    assert(scalar(db,"SELECT count(*) FROM device WHERE mac IS NOT NULL")==1);
    assert(scalar(db,"SELECT count(*) FROM audit WHERE owner=3")==2);
    Journal j={.id=4,.version=1,.rev=1,.day=20261231,.kind=1,.amount=33,.memo="Credit error"};
    assert(!store_journal(db,&j,false) && j.after.credit==33);
    assert(!store_journal(db,&j,true) && store_journal(db,&j,true)==STALE);
    j.rev++; j.kind=2; j.amount=34;
    assert(store_journal(db,&j,false)==BAD_INPUT);
    j.amount=33;
    assert(!store_journal(db,&j,false) && !j.after.credit && !store_journal(db,&j,true));
    assert(!store_schedule(db,4,6,j.day,2,30,5));
    j.rev++; j.kind=5; j.amount=150;
    assert(!store_journal(db,&j,false) && j.after.end==20270130 && !store_journal(db,&j,true));
    assert(scalar(db,"SELECT count(*) FROM journal WHERE owner=4")==3);
    assert(!sqlite3_close(db));
    puts("Registry migration, rollback, access, replacement, policy, retirement and race passed");
}
