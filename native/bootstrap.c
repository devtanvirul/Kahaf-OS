#define _GNU_SOURCE
#include "credentials.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <linux/fs.h>
#include <unistd.h>

/* state_lock already holds the private parent. Never initialize on normal boot.
 * Stage all files together so an interrupted setup cannot expose a partial state. */
static bool absent(const char *name)
{
    struct stat st;
    return lstat(name,&st)<0 && errno==ENOENT;
}

bool bootstrap(int parent)
{
    if (!absent("state") || !absent("billing.db") || !absent("admin.verifier"))
        return false;
    char stage[]=".first-run.XXXXXX";
    if (!mkdtemp(stage)) return false;
    int dir=open(stage,O_DIRECTORY|O_RDONLY|O_NOFOLLOW|O_CLOEXEC);
    if (dir<0 || fchdir(dir)) {
        if (dir>=0) close(dir);
        unlinkat(parent,stage,AT_REMOVEDIR);
        return false;
    }
    sqlite3 *db=NULL;
    bool ready=provision(dir,"init") && store_open("billing.db",true,&db)==OK &&
        registry_upgrade(db)==OK;
    if (db && sqlite3_close(db)!=SQLITE_OK) ready=false;
    if (ready && !fsync(dir) &&
        !syscall(SYS_renameat2,parent,stage,parent,"state",RENAME_NOREPLACE)) {
        close(dir);
        return !fsync(parent);
    }
    unlinkat(dir,"admin.verifier",0);
    unlinkat(dir,"billing.db-journal",0);
    unlinkat(dir,"billing.db",0);
    close(dir);
    unlinkat(parent,stage,AT_REMOVEDIR);
    return false;
}
