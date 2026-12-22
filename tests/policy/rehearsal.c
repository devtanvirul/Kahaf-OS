#define _GNU_SOURCE
#include "../../policy/pair.h"
#include <assert.h>
#include <fcntl.h>
#include <stdio.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

/* Only inside the fresh private history fixture. Neither name is live. */
static void verify(const char *folder,bool prior)
{
    char path[96];
    sqlite3 *db=NULL;
    sqlite3_stmt *q=NULL;
    int flags=SQLITE_OPEN_READONLY|SQLITE_OPEN_NOFOLLOW;
    snprintf(path,sizeof path,"%s/ledger.db",folder);
    assert(!sqlite3_open_v2(path,&db,flags,NULL));
    const char *sql=prior ? "SELECT id FROM customer WHERE name='another'" :
                            "SELECT id FROM customer WHERE name='History'";
    assert(!sqlite3_prepare_v2(db,sql,-1,&q,NULL) && sqlite3_step(q)==SQLITE_ROW);
    assert(sqlite3_column_int64(q,0)==1 && sqlite3_step(q)==SQLITE_DONE);
    assert(!sqlite3_finalize(q) && !sqlite3_close(db));
    snprintf(path,sizeof path,"%s/usage.db",folder);
    assert(!sqlite3_open_v2(path,&db,flags,NULL));
    sql="SELECT count(*),sum(down),sum(up),(SELECT count(*) FROM usage_cursor),"
        "(SELECT count(*) FROM usage_source) FROM usage_daily WHERE device=0";
    assert(!sqlite3_prepare_v2(db,sql,-1,&q,NULL) && sqlite3_step(q)==SQLITE_ROW);
    assert(sqlite3_column_int(q,0)==(prior ? 2 : 1));
    assert(sqlite3_column_int64(q,1)==(prior ? 84 : 55));
    assert(sqlite3_column_int64(q,2)==9007199254740993LL+(prior ? 4 : 0));
    assert(!sqlite3_column_int(q,3) && !sqlite3_column_int(q,4));
    assert(!sqlite3_finalize(q) && !sqlite3_close(db));
}

static void exchange_then_exit(void)
{
    pid_t pid=fork();
    assert(pid>=0);
    if (!pid) {
        /* No inherited SQLite connection may be used by the child. */
        if (renameat2(AT_FDCWD,"standby",AT_FDCWD,"rehearsal",RENAME_EXCHANGE)) _exit(1);
        _exit(0);
    }
    int status;
    assert(waitpid(pid,&status,0)==pid && WIFEXITED(status) && !WEXITSTATUS(status));
    int fd=open(".",O_DIRECTORY|O_RDONLY|O_CLOEXEC);
    assert(fd>=0 && !fsync(fd) && !close(fd));
}

void rehearse(sqlite3 *db,sqlite3 *traffic,sqlite3_int64 stamp)
{
    PairReview *r=NULL;
    PairImpact v;
    HistorySummary h={0};
    assert(!pair_review("backup",stamp,&r,&v));
    assert(!sqlite3_exec(traffic,"UPDATE usage_daily SET down=down+1",NULL,NULL,NULL));
    assert(pair_rehearse(r,stamp,&h)==STALE && access("rehearsal",F_OK));
    assert(pair_rehearse(r,stamp,&h)==BAD_INPUT && !h.up);
    pair_close(r);
    assert(!sqlite3_exec(traffic,"UPDATE usage_daily SET down=down-1",NULL,NULL,NULL));
    assert(!pair_review("backup",stamp,&r,&v));
    assert(!chmod("backup/ledger.db",0644));
    assert(pair_rehearse(r,stamp,&h)==STALE && access("rehearsal",F_OK));
    assert(!chmod("backup/ledger.db",0600));
    pair_close(r);
    assert(!pair_review("backup",stamp,&r,&v));
    assert(!sqlite3_exec(db,"UPDATE customer SET name='changed' WHERE id=1",NULL,NULL,NULL));
    assert(pair_rehearse(r,stamp,&h)==STALE && access("rehearsal",F_OK));
    pair_close(r);
    assert(!sqlite3_exec(db,"UPDATE customer SET name='another' WHERE id=1",NULL,NULL,NULL));
    assert(!pair_review("backup",stamp,&r,&v));
    assert(pair_rehearse(r,stamp+100,&h)==STALE && access("rehearsal",F_OK));
    pair_close(r);
    assert(!pair_snapshot("standby",stamp,&h));
    assert(!pair_review("backup",stamp,&r,&v));
    assert(!pair_rehearse(r,stamp,&h) && h.up==v.saved.up && h.down==v.saved.down);
    assert(pair_rehearse(r,stamp,&h)==BAD_INPUT);
    pair_close(r);
    assert(!pair_review("backup",stamp,&r,&v));
    assert(pair_rehearse(r,stamp,&h)!=OK);
    pair_close(r);
    verify("standby",true);
    verify("rehearsal",false);
    exchange_then_exit();
    verify("standby",false);
    verify("rehearsal",true);
    exchange_then_exit();
    verify("standby",true);
    verify("rehearsal",false);
    verify("backup",false);
    assert(!pair_review("standby",stamp,&r,&v));
    assert(!v.devices.changed && !v.accounts.changed && !v.billing.customers.changed &&
           v.current.up==v.saved.up && v.current.down==v.saved.down);
    pair_close(r);
    puts("PASS offline paired staging, stale review rejection, process exit and two-store rollback");
}
