#define _GNU_SOURCE
#include "mode_control.h"
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#define FILE_NAME "policy-mode.db"
#define MODE_ID "1263357764"

static bool execute(sqlite3 *db,const char *sql)
{
    return sqlite3_exec(db,sql,NULL,NULL,NULL)==SQLITE_OK;
}

static bool current(sqlite3 *db,ModeState *out)
{
    sqlite3_stmt *s=NULL;
    const char *sql="SELECT revision,mode FROM selected,pragma_application_id,"
        "pragma_user_version WHERE application_id=" MODE_ID " AND user_version=1"
        " AND singleton=1 AND (SELECT count(*) FROM selected)=1";
    bool ok=sqlite3_prepare_v2(db,sql,-1,&s,NULL)==SQLITE_OK &&
        sqlite3_step(s)==SQLITE_ROW && sqlite3_column_type(s,0)==SQLITE_INTEGER &&
        sqlite3_column_type(s,1)==SQLITE_INTEGER;
    if (ok) {
        sqlite3_int64 rev=sqlite3_column_int64(s,0),mode=sqlite3_column_int64(s,1);
        ok=rev>=0 && (mode==MODE_KAHAF || mode==MODE_OPENWRT) && sqlite3_step(s)==SQLITE_DONE;
        if (ok) *out=(ModeState){rev,(enum PolicyMode)mode};
    }
    return sqlite3_finalize(s)==SQLITE_OK && ok;
}

int mode_open(bool initialize,sqlite3 **out)
{
    if (!out) return BAD_INPUT;
    *out=NULL;
    struct stat st;
    if (stat(".",&st) || st.st_uid!=geteuid() || (st.st_mode&0077)) return DB_ERROR;
    if (initialize) {
        int fd=open(FILE_NAME,O_CREAT|O_EXCL|O_WRONLY|O_CLOEXEC|O_NOFOLLOW,0600);
        if (fd<0 || close(fd)) return DB_ERROR;
    }
    if (lstat(FILE_NAME,&st) || !S_ISREG(st.st_mode) || st.st_uid!=geteuid() ||
        st.st_nlink!=1 || (st.st_mode&0077)) return DB_ERROR;
    sqlite3 *db=NULL;
    ModeState state;
    if (sqlite3_open_v2(FILE_NAME,&db,SQLITE_OPEN_READWRITE|SQLITE_OPEN_NOFOLLOW,NULL) ||
        sqlite3_db_readonly(db,"main")!=0 ||
        !execute(db,"PRAGMA trusted_schema=OFF;PRAGMA journal_mode=DELETE;PRAGMA synchronous=EXTRA") ||
        (initialize && !execute(db,"BEGIN IMMEDIATE;PRAGMA application_id=" MODE_ID ";"
          "PRAGMA user_version=1;CREATE TABLE selected(singleton INTEGER PRIMARY KEY CHECK(singleton=1),"
          "revision INTEGER NOT NULL CHECK(revision>=0),mode INTEGER NOT NULL CHECK(mode IN(0,1))) STRICT;"
          "INSERT INTO selected VALUES(1,0,0);COMMIT")) || !current(db,&state)) {
        sqlite3_close(db);
        return DB_ERROR;
    }
    *out=db;
    return OK;
}

static bool valid(const ModeDriver *d)
{
    return d && d->hold && d->install && d->release;
}

int mode_recover(sqlite3 *db,const ModeDriver *d)
{
    ModeState state;
    if (!valid(d) || !d->hold(d->ctx) || !db || !sqlite3_get_autocommit(db) ||
        !current(db,&state) || !d->install(d->ctx,state.mode) || !d->release(d->ctx))
        return MODE_RECOVERY_REQUIRED;
    return OK;
}

int mode_read(sqlite3 *db,Admin *a,const Ticket *t,int64_t now,ModeState *out)
{
    if (!admin_authorized(a,t,now)) return FORBIDDEN;
    return db && out && sqlite3_get_autocommit(db) && current(db,out) ? OK : DB_ERROR;
}

int mode_change(sqlite3 *db,Admin *a,const Ticket *t,int64_t now,
                sqlite3_int64 expected,enum PolicyMode target,const ModeDriver *d)
{
    if (!admin_authorized(a,t,now)) return FORBIDDEN;
    if (!db || !valid(d) || (target!=MODE_KAHAF && target!=MODE_OPENWRT)) return BAD_INPUT;
    if (!execute(db,"BEGIN IMMEDIATE")) return DB_ERROR;
    ModeState old;
    int rc=DB_ERROR;
    if (!current(db,&old)) goto abort;
    if (expected!=old.revision) { rc=STALE; goto abort; }
    if (target==old.mode || expected==INT64_MAX) { rc=BAD_INPUT; goto abort; }
    if (!execute(db,"UPDATE selected SET revision=revision+1,mode=1-mode") ||
        sqlite3_changes(db)!=1) goto abort;
    ModeState next;
    if (!current(db,&next) || next.revision!=expected+1 || next.mode!=target) goto abort;
    if (!d->hold(d->ctx)) { rc=MODE_RECOVERY_REQUIRED; goto abort; }
    if (!d->install(d->ctx,target)) {
        if (!execute(db,"ROLLBACK") || !d->install(d->ctx,old.mode) || !d->release(d->ctx))
            return MODE_RECOVERY_REQUIRED;
        return MODE_ROLLED_BACK;
    }
    /* After ambiguous storage failure never guess which policy won. Close
     * the handle, reopen and reconcile the durable row under the guard. */
    if (!execute(db,"COMMIT") || !d->release(d->ctx)) return MODE_RECOVERY_REQUIRED;
    return OK;
abort:
    return execute(db,"ROLLBACK") ? rc : MODE_RECOVERY_REQUIRED;
}
