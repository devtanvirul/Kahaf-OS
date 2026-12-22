#define _POSIX_C_SOURCE 200809L
#include "follow.h"
#include <unistd.h>

#define REGISTRY "billing.db"

bool follow_private(const char *name,struct stat *st)
{
    return !lstat(name,st) && S_ISREG(st->st_mode) && st->st_uid==geteuid() &&
        !(st->st_mode&0077) && st->st_nlink==1;
}

bool follow_same(const char *name,const struct stat *old)
{
    struct stat st;
    return follow_private(name,&st) && st.st_dev==old->st_dev && st.st_ino==old->st_ino;
}

int follow_number(sqlite3 *db,const char *sql,sqlite3_int64 *out)
{
    sqlite3_stmt *q=NULL;
    int rc=sqlite3_prepare_v2(db,sql,-1,&q,NULL);
    if (!rc) rc=sqlite3_step(q);
    if (rc==SQLITE_ROW) { *out=sqlite3_column_int64(q,0); rc=SQLITE_OK; }
    sqlite3_finalize(q);
    return rc;
}

void follow_close(sqlite3 **db)
{
    if (*db) sqlite3_close(*db);
    *db=NULL;
}

bool follow_open(const char *name,int flags,sqlite3 **db)
{
    if (!sqlite3_open_v2(name,db,flags|SQLITE_OPEN_NOFOLLOW,NULL) &&
        !sqlite3_busy_timeout(*db,2000) &&
        !sqlite3_exec(*db,"PRAGMA trusted_schema=OFF; PRAGMA synchronous=FULL",NULL,NULL,NULL)) return true;
    follow_close(db);
    return false;
}

bool follow_billing(sqlite3 **db,struct stat *file,sqlite3_int64 *version)
{
    if (*db && follow_same(REGISTRY,file)) return true;
    follow_close(db);
    *version=-1;
    sqlite3_int64 ok=0;
    if (follow_private(REGISTRY,file) &&
        follow_open(REGISTRY,SQLITE_OPEN_READONLY,db) && follow_same(REGISTRY,file) &&
        !follow_number(*db,"SELECT (SELECT application_id FROM pragma_application_id)=1262572358 "
            "AND (SELECT user_version FROM pragma_user_version)=2",&ok) && ok) return true;
    follow_close(db);
    return false;
}

bool follow_current(const struct stat *file) { return follow_same(REGISTRY,file); }
