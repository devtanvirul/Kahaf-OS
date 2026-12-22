#define _GNU_SOURCE
#include "../backend/snapshot.h"
#include "../backend/registry.h"
#include <assert.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

/* Test-only. No arguments or external database inputs. The script runs
 * this fixture in a private empty workspace. Never link an installer. */
static void check(const char *path,unsigned rev)
{
    sqlite3 *db=NULL;
    Entry e;
    assert(!store_open(path,false,&db));
    assert(!store_latest(db,1,&e) && e.account.revision==rev);
    assert(e.account.plan.credit==(rev ? 250 : 0));
    if (rev) assert(e.amount==1250 && e.account.last_request==10);
    assert(!sqlite3_close(db));
}

static void simulate_loss(bool exchanged)
{
    pid_t pid=fork();
    assert(pid>=0);
    if (!pid) {
        if (exchanged)
            assert(!renameat2(AT_FDCWD,"active",AT_FDCWD,"candidate",RENAME_EXCHANGE));
        _exit(0);
    }
    int status;
    assert(waitpid(pid,&status,0)==pid && WIFEXITED(status) && !WEXITSTATUS(status));
}

int main(void)
{
    char dir[]="rehearsal-XXXXXX";
    umask(0077);
    assert(mkdtemp(dir) && !chdir(dir) && !mkdir("active",0700));
    sqlite3 *db=NULL;
    assert(!store_open("active/ledger.db",true,&db));
    assert(!store_create(db,1,(Plan){20260131,31,5,500,0,false,false}));
    assert(!registry_upgrade(db));
    assert(!ledger_snapshot(db,"original"));
    Entry e;
    assert(!store_apply(db,1,0,10,20260131,PAY,1250,AUTO,&e));
    assert(!ledger_snapshot(db,"preflight"));
    assert(!ledger_recover(db,"original","candidate"));
    assert(!sqlite3_close(db));
    simulate_loss(false);
    check("active/ledger.db",1);
    check("candidate/ledger.db",0);
    simulate_loss(true);
    check("active/ledger.db",0);
    check("candidate/ledger.db",1);
    /* Simulated rejection after inspection. Restore the previous directory
     * without reapplying payments, overwriting or deleting either copy. */
    assert(!renameat2(AT_FDCWD,"active",AT_FDCWD,"candidate",RENAME_EXCHANGE));
    int fd=open(".",O_RDONLY|O_DIRECTORY|O_CLOEXEC);
    assert(fd>=0 && !fsync(fd) && !close(fd));
    check("active/ledger.db",1);
    check("preflight/ledger.db",1);
    check("candidate/ledger.db",0);
    check("original/ledger.db",0);
    puts("PASS disposable offline exchange, process loss and rollback with both revisions retained");
}
