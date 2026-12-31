#define _GNU_SOURCE
#include "snapshot.h"
#include <fcntl.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static bool label(const char *s)
{
    return s && *s && strlen(s)<=48 &&
        strspn(s,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")==strlen(s);
}

static bool private_path(const char *path,bool directory)
{
    struct stat st;
    return !lstat(path,&st) && st.st_uid==geteuid() && !(st.st_mode&0077) &&
        (directory ? S_ISDIR(st.st_mode) : (S_ISREG(st.st_mode) && st.st_nlink==1));
}

/* Compare all application objects including trigger bodies and optional
 * modules. The reference is a trusted store at the intended schema. */
static bool same_schema(sqlite3 *a,sqlite3 *b)
{
    const char *sql="SELECT type,name,tbl_name,sql FROM sqlite_schema "
                    "WHERE sql IS NOT NULL AND NOT (type='table' AND name='tariff' AND sql='" TARIFF_SCHEMA "') "
                    "AND NOT (type='table' AND name='plan_batch' AND sql='" PLAN_LOG "') "
                    "AND NOT (type='table' AND name='journal' AND sql='" JOURNAL_SCHEMA "') "
                    "AND NOT (type='table' AND name='customer_card' AND sql='" CARD_SCHEMA "') "
                    "AND NOT (type='table' AND name='receipt_edit' AND sql='" EDIT_SCHEMA "') "
                    "AND NOT (type='table' AND name='device_label' AND sql='" LABEL_SCHEMA "') ORDER BY type,name";
    sqlite3_stmt *x=NULL,*y=NULL;
    bool match=false;
    if (sqlite3_prepare_v2(a,sql,-1,&x,NULL) || sqlite3_prepare_v2(b,sql,-1,&y,NULL))
        goto done;
    for (;;) {
        int i=sqlite3_step(x),j=sqlite3_step(y);
        if (i==SQLITE_DONE && j==SQLITE_DONE) { match=true; break; }
        if (i!=SQLITE_ROW || j!=SQLITE_ROW) break;
        for (int k=0;k<4;k++) {
            const unsigned char *p=sqlite3_column_text(x,k),*q=sqlite3_column_text(y,k);
            int n=sqlite3_column_bytes(x,k);
            if (!p || !q || n!=sqlite3_column_bytes(y,k) || memcmp(p,q,(size_t)n)) goto done;
        }
    }
done:
    if (sqlite3_finalize(x)) match=false;
    if (sqlite3_finalize(y)) match=false;
    return match;
}

static bool valid(sqlite3 *db,sqlite3 *reference)
{
    sqlite3_stmt *s=NULL;
    const char *sql="SELECT application_id,user_version FROM pragma_application_id,pragma_user_version";
    if (sqlite3_prepare_v2(reference,sql,-1,&s,NULL)) return false;
    int version=sqlite3_step(s)==SQLITE_ROW && sqlite3_column_int(s,0)==1262572358 ?
        sqlite3_column_int(s,1) : 0;
    if (sqlite3_finalize(s) || (version!=1 && version!=2) || !same_schema(db,reference))
        return false;
    if (sqlite3_prepare_v2(db,sql,-1,&s,NULL)) return false;
    bool ok=sqlite3_step(s)==SQLITE_ROW && sqlite3_column_int(s,0)==1262572358 &&
        sqlite3_column_int(s,1)==version;
    if (sqlite3_finalize(s) || !ok) return false;
    if (sqlite3_prepare_v2(db,"PRAGMA integrity_check(1)",-1,&s,NULL)) return false;
    const unsigned char *result=sqlite3_step(s)==SQLITE_ROW ? sqlite3_column_text(s,0) : NULL;
    ok=result && !strcmp((const char *)result,"ok") && sqlite3_step(s)==SQLITE_DONE;
    if (sqlite3_finalize(s) || !ok) return false;
    sql="SELECT 1 FROM ledger GROUP BY id HAVING min(rev)<>0 OR max(rev)<>count(*)-1 LIMIT 1";
    if (sqlite3_prepare_v2(db,sql,-1,&s,NULL)) return false;
    ok=sqlite3_step(s)==SQLITE_DONE;
    return !sqlite3_finalize(s) && ok;
}

static bool sync_path(const char *path)
{
    int fd=open(path,O_RDONLY|O_NOFOLLOW|O_CLOEXEC);
    if (fd<0) return false;
    int rc=fsync(fd);
    return !close(fd) && !rc;
}

static int publish(sqlite3 *source,sqlite3 *reference,const char *name)
{
    if (!source || !reference || !label(name) || !private_path(".",true) ||
        !sqlite3_get_autocommit(source) || !sqlite3_get_autocommit(reference)) return BAD_INPUT;
    char tmp[]=".stage-XXXXXX",path[64],journal[80];
    if (!mkdtemp(tmp)) return DB_ERROR;
    snprintf(path,sizeof path,"%s/ledger.db",tmp);
    snprintf(journal,sizeof journal,"%s-journal",path);
    sqlite3 *dest=NULL;
    int fd=open(path,O_RDWR|O_CREAT|O_EXCL|O_NOFOLLOW|O_CLOEXEC,0600);
    if (fd<0 || close(fd) ||
        sqlite3_open_v2(path,&dest,SQLITE_OPEN_READWRITE|SQLITE_OPEN_NOFOLLOW,NULL)) goto done;
    if (sqlite3_exec(dest,"PRAGMA trusted_schema=OFF; PRAGMA synchronous=EXTRA",NULL,NULL,NULL))
        goto done;
    sqlite3_backup *copy=sqlite3_backup_init(dest,"main",source,"main");
    if (!copy) goto done;
    /* One read snapshot. Never retry indefinitely on writer contention. */
    int step=sqlite3_backup_step(copy,-1);
    if (sqlite3_backup_finish(copy) || step!=SQLITE_DONE) goto done;
    if (sqlite3_close(dest)) goto done;
    dest=NULL;
    if (store_open(path,false,&dest) || !valid(dest,reference)) goto done;
    if (sqlite3_close(dest)) goto done;
    dest=NULL;
    if (!private_path(path,false) || !sync_path(path) || !sync_path(tmp) ||
        renameat2(AT_FDCWD,tmp,AT_FDCWD,name,RENAME_NOREPLACE)) goto done;
    return sync_path(".") ? OK : DB_ERROR;
done:
    if (dest) sqlite3_close(dest);
    unlink(journal);
    unlink(path);
    rmdir(tmp);
    return DB_ERROR;
}

int ledger_snapshot(sqlite3 *source,const char *name)
{
    return publish(source,source,name);
}

static int open_snapshot(const char *snapshot,sqlite3 **out)
{
    if (!label(snapshot) || !private_path(".",true) || !private_path(snapshot,true))
        return BAD_INPUT;
    char path[80];
    snprintf(path,sizeof path,"%s/ledger.db",snapshot);
    if (!private_path(path,false)) return BAD_INPUT;
    const char *suffix[]={"-journal","-wal","-shm"};
    for (size_t i=0;i<3;i++) {
        struct stat st;
        char side[96];
        snprintf(side,sizeof side,"%s%s",path,suffix[i]);
        if (!lstat(side,&st) || errno!=ENOENT) return BAD_INPUT;
    }
    if (!sqlite3_open_v2(path,out,SQLITE_OPEN_READONLY|SQLITE_OPEN_NOFOLLOW,NULL) &&
        !sqlite3_exec(*out,"PRAGMA trusted_schema=OFF; PRAGMA query_only=ON",NULL,NULL,NULL))
        return OK;
    sqlite3_close(*out);
    *out=NULL;
    return DB_ERROR;
}

int ledger_recover(sqlite3 *reference,const char *snapshot,const char *name)
{
    if (!reference) return BAD_INPUT;
    sqlite3 *source=NULL;
    int rc=open_snapshot(snapshot,&source);
    if (!rc) rc=publish(source,reference,name);
    if (source && sqlite3_close(source)) return DB_ERROR;
    return rc;
}

int ledger_usable(sqlite3 *reference,const char *snapshot)
{
    sqlite3 *source=NULL;
    int rc=open_snapshot(snapshot,&source);
    if (!rc && !valid(source,reference ? reference : source)) rc=DB_ERROR;
    if (source && sqlite3_close(source)) return DB_ERROR;
    return rc;
}

int ledger_check(const char *snapshot)
{
    return ledger_usable(NULL,snapshot);
}
