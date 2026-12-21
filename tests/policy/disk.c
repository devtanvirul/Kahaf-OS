#define _DEFAULT_SOURCE
/* Test fixture only. The VM is killed while this connection is open. */
#include "../../backend/registry.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

int main(int argc,char **argv)
{
    sqlite3 *db=NULL;
    Entry before,after;
    assert(argc==3 && store_open(argv[1],false,&db)==OK);
    assert(store_latest(db,2,&before)==OK);
    if (!strcmp(argv[2],"pay")) {
        assert(before.amount==500 && before.op==PAY);
        assert(store_apply(db,2,before.account.revision,before.account.last_request+1,
                           20261221,PAY,1000,AUTO,&after)==OK);
        assert(after.months==2);
        puts("CUT_COMMITTED");
    } else {
        assert(before.amount==1000 && before.months==2 && before.op==PAY);
        assert(before.account.revision==2 && before.account.plan.end==20270320);
        assert(store_apply(db,2,before.account.revision-1,before.account.last_request,
                           20261221,PAY,1000,AUTO,&after)==REPLAY);
        assert(store_latest(db,2,&after)==OK);
        assert(after.account.revision==before.account.revision);
        assert(after.account.plan.end==before.account.plan.end);
        printf("RETAINED revision=%llu end=%d amount=1000\n",
               (unsigned long long)after.account.revision,after.account.plan.end);
        if (!strcmp(argv[2],"verify")) {
            assert(sqlite3_close(db)==SQLITE_OK);
            return 0;
        }
        assert(!strcmp(argv[2],"dirty"));
        assert(sqlite3_exec(db,"BEGIN IMMEDIATE; UPDATE ledger SET amount=1 WHERE id=2",
                            NULL,NULL,NULL)==SQLITE_OK);
        assert(sqlite3_changes(db)>0 && sqlite3_db_cacheflush(db)==SQLITE_OK);
        sync(); /* Force dirty pages and the journal out before cutting the VM. */
        puts("CUT_UNCOMMITTED");
    }
    assert(fflush(stdout)==0);
    for (;;) pause();
}
