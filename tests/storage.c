#include "../backend/storage.h"
#include <assert.h>
#include <signal.h>
#include <stdio.h>
#include <sys/wait.h>
#include <unistd.h>

static const char *path;
static sqlite3 *open_db(void)
{
    sqlite3 *db=NULL;
    assert(store_open(path,false,&db)==OK);
    return db;
}

static void close_db(sqlite3 *db) { assert(!sqlite3_close(db)); }
static void sql(sqlite3 *db, const char *query)
{
    assert(!sqlite3_exec(db,query,NULL,NULL,NULL));
}
static int stop(void *unused)
{
    (void)unused;
    raise(SIGKILL);
    return 1;
}
static int reject(void *unused) { (void)unused; return 1; }

static int payment(sqlite3 *db)
{
    Entry e;
    return store_apply(db,1,0,10,20260131,PAY,1250,AUTO,&e);
}

/* Parent holds no open SQLite handles while forking. */
static void crash(bool during)
{
    pid_t pid=fork();
    assert(pid>=0);
    if (!pid) {
        sqlite3 *db=open_db();
        if (during) sqlite3_commit_hook(db,stop,NULL);
        assert(payment(db)==OK);
        if (!during) raise(SIGKILL);
        _exit(1);
    }
    int status;
    assert(waitpid(pid,&status,0)==pid && WIFSIGNALED(status) && WTERMSIG(status)==SIGKILL);
}

/* Force dirty pages onto disk before a simulated process loss. */
static void hot_journal(void)
{
    pid_t pid=fork();
    assert(pid>=0);
    if (!pid) {
        sqlite3 *db=open_db();
        sql(db,"BEGIN IMMEDIATE; DELETE FROM ledger");
        assert(sqlite3_db_cacheflush(db)==SQLITE_OK);
        _exit(0);
    }
    int status;
    assert(waitpid(pid,&status,0)==pid && WIFEXITED(status) && !WEXITSTATUS(status));
}

static void race(void)
{
    pid_t p[8];
    for (int i=0;i<8;i++) {
        p[i]=fork();
        assert(p[i]>=0);
        if (!p[i]) {
            sqlite3 *db=open_db();
            int r=payment(db);
            close_db(db);
            _exit(r==OK ? 0 : r==REPLAY ? 1 : 2);
        }
    }
    int wins=0;
    for (int i=0;i<8;i++) {
        int status;
        assert(waitpid(p[i],&status,0)==p[i] && WIFEXITED(status));
        assert(WEXITSTATUS(status)<=1);
        wins+=WEXITSTATUS(status)==0;
    }
    assert(wins==1);
}

int main(int argc, char **argv)
{
    assert(argc==2);
    path=argv[1];
    sqlite3 *db=NULL;
    Entry e;
    Plan plan={20260131,31,5,500,0,false,false};
    assert(store_open(":memory:",true,&db)==BAD_INPUT);
    assert(store_open(path,false,&db)==DB_ERROR && !db && access(path,F_OK)!=0);
    assert(store_open(path,true,&db)==OK);
    assert(store_create(db,UINT64_MAX,plan)==BAD_INPUT);
    assert(store_create(db,1,plan)==OK);
    assert(store_create(db,1,plan)==EXISTS);
    assert(!store_latest(db,1,&e) && !e.account.monthly_only);
    /* The v1 store has no customer registry. */
    assert(!store_tariff(db,1,&(Tariff){0}));
    assert(store_tariff_save(db,0,0,20261231,0)==BAD_INPUT);
    assert(store_latest(db,2,&e)==MISSING);
    sqlite3_commit_hook(db,reject,NULL);
    assert(payment(db)==DB_ERROR);
    close_db(db);
    assert(store_open(path,true,&db)==DB_ERROR && !db);
    crash(true);
    db=open_db();
    assert(store_latest(db,1,&e)==OK && !e.account.revision && !e.account.plan.credit);
    close_db(db);
    crash(false);
    hot_journal();
    db=open_db();
    assert(payment(db)==REPLAY);
    assert(store_latest(db,1,&e)==OK && e.account.revision==1 && e.amount==1250 &&
           e.months==2 && e.account.plan.end==20260331 && e.account.plan.credit==250);
    assert(store_apply(db,1,0,11,20260131,PAY,500,AUTO,&e)==STALE);
    assert(store_apply(db,1,1,11,20260130,PAY,500,AUTO,&e)==CLOCK_BACK);
    assert(store_apply(db,1,1,11,20260131,CORRECT,-1,AUTO,&e)!=OK);
    assert(store_apply(db,1,1,11,20260131,CORRECT,500,AUTO,&e)==OK);
    assert(e.account.plan.end==20260228 && e.account.plan.credit==0);
    close_db(db);
    db=open_db();
    assert(store_apply(db,1,2,12,20260201,CORRECT,800,PAID_END,&e)==OK);
    close_db(db);
    db=open_db();
    assert(store_apply(db,1,3,13,20260202,UNDO,0,AUTO,&e)==OK);
    assert(e.account.plan.end==plan.end && !e.account.plan.credit);
    assert(store_apply(db,1,4,14,20260202,UNDO,0,AUTO,&e)==STALE);
    assert(payment(db)==REPLAY);
    sql(db,"PRAGMA user_version=2");
    close_db(db);
    assert(store_open(path,false,&db)==DB_ERROR && !db);
    assert(!unlink(path));
    assert(store_open(path,true,&db)==OK);
    assert(store_create(db,1,plan)==OK);
    close_db(db);
    race();
    db=open_db();
    assert(store_latest(db,1,&e)==OK && e.account.revision==1);
    close_db(db);
    db=open_db();
    sql(db,"PRAGMA max_page_count=1");
    uint64_t rev=1;
    while (rev<10000) {
        int rc=store_apply(db,1,rev,rev+10,20260131,PAY,1,AUTO,&e);
        if (rc==DB_ERROR) break;
        assert(rc==OK);
        ++rev;
    }
    assert(rev<10000);
    close_db(db);
    db=open_db();
    assert(store_latest(db,1,&e)==OK && e.account.revision==rev);
    assert(store_apply(db,1,rev,rev+10,20260131,PAY,1,AUTO,&e)==OK);
    close_db(db);
    FILE *f=fopen(path,"wb");
    assert(f && fputs("broken database header",f)>=0 && !fclose(f));
    assert(store_open(path,false,&db)==DB_ERROR && !db);
    puts("SQLite restart, commit failure, crash, replay, correction, undo and race passed");
}
