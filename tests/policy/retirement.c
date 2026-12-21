#include "../../policy/scheduler.h"
#include "../../backend/registry.h"
#include <assert.h>
#include <stdio.h>
#include <sys/wait.h>
#include <unistd.h>

static const sqlite3_int64 boundary=1798740000;
static const char *one="02ABCD000001",*two="02ABCD000002",*three="02ABCD000003";
static sqlite3 *db,*r;
static const char *registry,*ledger;
static Snapshot sample;

static int source(void *ctx,sqlite3_int64 requested,Snapshot *out)
{
    (void)ctx;
    if (requested!=sample.stamp) return SQLITE_NOTFOUND;
    *out=sample;
    return SQLITE_OK;
}

static void edit(enum Change op,int owner,int version,int device,const char *mac)
{
    sqlite3 *w=NULL;
    assert(!store_open(registry,op==ENROLL && owner==1,&w));
    if (op==ENROLL) assert(!registry_upgrade(w));
    ChangeSet c={op,owner,version,version+1,device,20261231,"Lab","01700",mac,3,
                 {20261231,31,5,500,0,false,false}};
    assert(!registry_change(w,&c));
    assert(!sqlite3_close(w));
}

static void reopen(void)
{
    assert(!sqlite3_open(ledger,&db) && !schedule_init(db));
    assert(!sqlite3_open_v2(registry,&r,SQLITE_OPEN_READONLY,NULL));
}

static void stop(void)
{
    assert(!sqlite3_close(db) && !sqlite3_close(r));
}

static void totals(int day,int customer,int device,int up,int down)
{
    sqlite3_stmt *q=NULL;
    assert(!sqlite3_prepare_v2(db,"SELECT up,down FROM usage_daily "
        "WHERE day=? AND customer=? AND device=?",-1,&q,NULL));
    assert(!sqlite3_bind_int(q,1,day) && !sqlite3_bind_int(q,2,customer));
    assert(!sqlite3_bind_int(q,3,device));
    if (up<0) assert(sqlite3_step(q)==SQLITE_DONE);
    else {
        assert(sqlite3_step(q)==SQLITE_ROW);
        assert(sqlite3_column_int64(q,0)==up && sqlite3_column_int64(q,1)==down);
    }
    assert(!sqlite3_finalize(q));
}

static UsageStatus status(int offset)
{
    UsageStatus s;
    assert(!usage_status(db,boundary+offset,&s));
    return s;
}

static int tick(int offset)
{
    return usage_tick(db,r,boundary+offset,true,source,NULL);
}

static void cut(sqlite3_context *ctx,int argc,sqlite3_value **argv)
{
    (void)ctx;
    (void)argc;
    (void)argv;
    _exit(77);
}

static void interrupt_delivery(int final)
{
    stop();
    pid_t child=fork();
    assert(child>=0);
    if (!child) {
        reopen();
        assert(!sqlite3_create_function(db,"cut",0,SQLITE_UTF8,NULL,cut,NULL,NULL));
        assert(!sqlite3_exec(db,"CREATE TEMP TRIGGER crash BEFORE DELETE ON usage_pending "
            "BEGIN SELECT cut(); END",NULL,NULL,NULL));
        if (final) usage_finalize(db,r,sample.stamp,11,2,source,NULL);
        else usage_tick(db,r,sample.stamp,true,source,NULL);
        _exit(1);
    }
    int code;
    assert(waitpid(child,&code,0)==child && WIFEXITED(code) && WEXITSTATUS(code)==77);
    reopen();
}

int main(int argc,char **argv)
{
    assert(argc==3);
    registry=argv[1];
    ledger=argv[2];
    edit(ENROLL,1,0,0,NULL);
    edit(ENROLL,2,0,0,NULL);
    edit(ATTACH,1,1,11,one);
    edit(ATTACH,1,2,12,two);
    reopen();
    sample=(Snapshot){boundary-50,2,{{11,2,one,1,1,0,0},{12,3,two,1,1,0,0}}};
    assert(!tick(-50));
    assert(usage_retire_detached(db,r,11)==SQLITE_CONSTRAINT);
    assert(usage_retire_detached(db,r,99)==SQLITE_NOTFOUND);
    sample=(Snapshot){boundary-20,2,{{11,2,one,1,2,12,21},{12,3,two,1,2,3,4}}};
    assert(usage_finalize(db,r,sample.stamp,11,9,source,NULL)==SQLITE_CONSTRAINT);
    sample.rows[0]=(Counter){11,2,one,2,1,0,0};
    assert(usage_finalize(db,r,sample.stamp,11,2,source,NULL)==SQLITE_CONSTRAINT);
    sample.rows[0]=(Counter){11,2,one,1,2,12,21};
    assert(!status(-20).pending);
    UsageClosure closure;
    assert(usage_closure(db,11,&closure)==SQLITE_NOTFOUND);
    interrupt_delivery(1);
    assert(!usage_closure(db,11,&closure) && closure.state==USAGE_CLOSING);
    assert(closure.committed_at==boundary-50 && status(1).overdue_day==20261231);
    assert(status(-20).pending==2 && status(-20).closing==1 && !status(-20).retired);
    totals(20261231,1,0,0,0);

    /* An out-of-order change cannot move captured bytes to the new owner. */
    edit(DETACH,1,3,11,NULL);
    edit(ATTACH,2,1,21,one);
    assert(!sqlite3_exec(db,"UPDATE usage_pending SET binding=99 WHERE device=11",NULL,NULL,NULL));
    assert(usage_drain(db,r)==SQLITE_CONSTRAINT);
    assert(status(-19).pending==2 && status(-19).closing==1);
    totals(20261231,1,0,0,0);
    assert(!sqlite3_exec(db,"UPDATE usage_pending SET binding=2 WHERE device=11",NULL,NULL,NULL));
    assert(!usage_drain(db,r) && !usage_drain(db,r));
    assert(status(-19).retired==1 && !status(-19).pending && !status(-19).closing);
    assert(!usage_closure(db,11,&closure) && closure.state==USAGE_FINAL);
    assert(closure.committed_at==boundary-20 && closure.customer==1 && closure.binding==2);
    totals(20261231,1,11,12,21);
    totals(20261231,1,0,15,25);
    totals(20261231,2,0,-1,0);
    assert(!usage_retire_detached(db,r,11) && !status(-19).incomplete);
    assert(tick(-20)==SQLITE_CONSTRAINT);

    sample=(Snapshot){boundary-10,2,{{12,3,two,1,3,5,6},{21,2,one,1,1,0,0}}};
    assert(!tick(-10));
    assert(tick(1)==SQLITE_NOTFOUND);
    stop();
    reopen();
    assert(status(1).overdue_day==20261231 && status(1).boundary==boundary);
    sample=(Snapshot){boundary,2,{{12,3,two,1,4,7,9},{21,2,one,1,2,40,50}}};
    assert(tick(1)==SQLITE_BUSY);
    assert(!status(1).overdue_day);
    totals(20261231,1,0,19,30);
    totals(20261231,2,0,40,50);

    sample=(Snapshot){boundary+10,2,{{12,3,two,1,5,9,11},{21,2,one,1,3,44,55}}};
    interrupt_delivery(0);
    edit(RETIRE,1,4,0,NULL);
    assert(!usage_retire_detached(db,r,12));
    assert(!usage_retire_detached(db,r,12));
    assert(status(11).incomplete==1 && status(11).retired==1);
    assert(!usage_closure(db,12,&closure) && closure.state==USAGE_INCOMPLETE);
    assert(closure.committed_at==boundary+10 && closure.customer==1);
    totals(20270101,1,0,2,2);
    totals(20270101,2,0,4,5);
    sample=(Snapshot){boundary+20,1,{{21,2,one,1,4,56,62}}};
    assert(!tick(20));
    totals(20270101,2,0,16,12);
    edit(REPLACE_MAC,2,2,21,three);
    assert(usage_retire_detached(db,r,21)==SQLITE_CONSTRAINT);
    sample=(Snapshot){boundary+25,1,{{21,3,three,2,1,0,0}}};
    assert(!tick(25));
    sample=(Snapshot){boundary+30,1,{{21,3,three,2,2,1,3}}};
    assert(!usage_finalize(db,r,sample.stamp,21,3,source,NULL));
    assert(tick(30)==SQLITE_CONSTRAINT);
    edit(DETACH,2,3,21,NULL);
    stop();
    reopen();
    UsageStatus s=status(90000);
    assert(!s.overdue_day && !s.pending && s.retired==2 && s.incomplete==1);
    totals(20270101,2,0,17,15);
    totals(20261231,1,11,12,21);
    stop();
    puts("PASS final capture, interrupted MAC transfer, incomplete retirement and dated gap recovery");
}
