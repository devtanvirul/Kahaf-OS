#define _GNU_SOURCE
#include "pair.h"
#include "scheduler.h"
#include "usage_store.h"
#include "../backend/snapshot.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static bool private_item(const char *path,bool directory)
{
    struct stat st;
    return !lstat(path,&st) && st.st_uid==geteuid() && !(st.st_mode&0077) &&
        (directory ? S_ISDIR(st.st_mode) : S_ISREG(st.st_mode) && st.st_nlink==1);
}

static bool valid_name(const char *name)
{
    return name && *name && strncmp(name,"work_",5) && strlen(name)<=48 &&
        strspn(name,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")==strlen(name);
}

static bool reader(const char *path,sqlite3 **db)
{
    return private_item(path,false) &&
        !sqlite3_open_v2(path,db,SQLITE_OPEN_READONLY|SQLITE_OPEN_NOFOLLOW,NULL) &&
        !sqlite3_exec(*db,"PRAGMA trusted_schema=OFF;PRAGMA query_only=ON",NULL,NULL,NULL);
}

static bool synced(const char *path)
{
    int fd=open(path,O_RDONLY|O_CLOEXEC|O_NOFOLLOW);
    if (fd<0) return false;
    int rc=fsync(fd);
    return !close(fd) && !rc;
}

static bool fixed(sqlite3 *db)
{
    int moved=1;
    return !sqlite3_file_control(db,"main",SQLITE_FCNTL_HAS_MOVED,&moved) && !moved;
}

/* Lock the registry before copying it. DELETE journal readers prevent a
 * writer from committing a replacement until the usage snapshot finishes.
 * The copied registry supplies the actual ownership lookups. */
static int build(sqlite3 *reference,const char *saved,const char *name,
                 sqlite3_int64 now,HistorySummary *out)
{
    if (!valid_name(name) || !out || !private_item(".",true) ||
        (saved && (!valid_name(saved) || !private_item(saved,true) || !reference)))
        return BAD_INPUT;
    char billing[80]="billing.db",usage[80]="usage.db";
    if (saved) {
        snprintf(billing,sizeof billing,"%s/ledger.db",saved);
        snprintf(usage,sizeof usage,"%s/usage.db",saved);
        const char *suffix[]={"-journal","-wal","-shm"};
        for (int i=0;i<3;i++) {
            char file[96];
            struct stat st;
            snprintf(file,sizeof file,"%s%s",usage,suffix[i]);
            if (!lstat(file,&st) || errno!=ENOENT) return BAD_INPUT;
        }
    }
    unsigned char nonce[12];
    sqlite3_randomness(sizeof nonce,nonce);
    char stage[32]="work_";
    for (int i=0;i<12;i++) snprintf(stage+5+2*i,3,"%02x",nonce[i]);
    char ledger[64],daily[64],journal[80];
    snprintf(ledger,sizeof ledger,"%s/ledger.db",stage);
    snprintf(daily,sizeof daily,"%s/usage.db",stage);
    snprintf(journal,sizeof journal,"%s-journal",daily);
    sqlite3 *guard=NULL,*source=NULL,*records=NULL,*copy=NULL,*dest=NULL;
    sqlite3_stmt *hold=NULL;
    bool created=false;
    int rc=DB_ERROR;
    HistorySummary summary={0};
    if (!reader(billing,&guard) || !reader(usage,&records) ||
        sqlite3_exec(guard,"BEGIN; SELECT id FROM customer LIMIT 1",NULL,NULL,NULL) ||
        sqlite3_prepare_v2(guard,"SELECT 1 FROM pragma_user_version WHERE user_version=2 AND "
            "(SELECT journal_mode FROM pragma_journal_mode)='delete'",-1,&hold,NULL) ||
        sqlite3_step(hold)!=SQLITE_ROW) goto done;
    if (!saved && !reader(billing,&source)) goto done;
    if (saved ? ledger_recover(reference,saved,stage) : ledger_snapshot(source,stage)) goto done;
    created=true;
    int fd=open(daily,O_RDWR|O_CREAT|O_EXCL|O_CLOEXEC|O_NOFOLLOW,0600);
    if (fd<0 || close(fd) || !reader(ledger,&copy) ||
        sqlite3_open_v2(daily,&dest,SQLITE_OPEN_READWRITE|SQLITE_OPEN_NOFOLLOW,NULL) ||
        schedule_init(dest) || !usage_upgrade(dest) ||
        history_copy(records,copy,dest,now,&summary)) goto done;
    if (sqlite3_close(dest)) goto done;
    dest=NULL;
    if (sqlite3_close(copy)) goto done;
    copy=NULL;
    if (!fixed(guard) || !fixed(records) || !synced(daily) || !synced(stage) ||
        renameat2(AT_FDCWD,stage,AT_FDCWD,name,RENAME_NOREPLACE)) goto done;
    created=false;
    if (synced(".")) {
        *out=summary;
        rc=OK;
    }
done:
    if (dest) sqlite3_close(dest);
    if (copy) sqlite3_close(copy);
    if (records) sqlite3_close(records);
    if (source) sqlite3_close(source);
    sqlite3_finalize(hold);
    if (guard) sqlite3_close(guard);
    if (created) {
        unlink(journal);
        unlink(daily);
        unlink(ledger);
        rmdir(stage);
    }
    return rc;
}

int pair_snapshot(const char *name,sqlite3_int64 now,HistorySummary *out)
{
    return build(NULL,NULL,name,now,out);
}

int pair_candidate(sqlite3 *reference,const char *name,const char *candidate,
                   sqlite3_int64 now,HistorySummary *out)
{
    if (!name) return BAD_INPUT;
    return build(reference,name,candidate,now,out);
}
