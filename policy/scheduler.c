#define _POSIX_C_SOURCE 200809L
#include "scheduler.h"
#include "collector_internal.h"
#include <string.h>
#include <time.h>
#include <errno.h>

static int exec(sqlite3 *db,const char *sql)
{
    return sqlite3_exec(db,sql,NULL,NULL,NULL);
}

int schedule_init(sqlite3 *db)
{
    int rc=rollup_init(db);
    if (!rc) rc=collector_schema(db);
    if (rc) return rc;
    return exec(db,
        "CREATE TABLE IF NOT EXISTS usage_pending("
        "device INTEGER PRIMARY KEY,binding INTEGER NOT NULL,mac TEXT NOT NULL,"
        "epoch INTEGER NOT NULL,seq INTEGER NOT NULL,up INTEGER NOT NULL,"
        "down INTEGER NOT NULL,stamp INTEGER NOT NULL,total INTEGER NOT NULL) STRICT;");
}

static int begin(sqlite3 *db,sqlite3 *r)
{
    if (!db || !r || !sqlite3_get_autocommit(db) || !sqlite3_get_autocommit(r) ||
        sqlite3_db_readonly(r,"main")!=1) return SQLITE_MISUSE;
    int rc=exec(r,"BEGIN");
    if (rc) return rc;
    rc=exec(db,"BEGIN IMMEDIATE");
    if (rc) exec(r,"ROLLBACK");
    return rc;
}

static int finish(sqlite3 *db,sqlite3 *r,int rc)
{
    if (!rc) rc=exec(db,"COMMIT");
    if (rc && !sqlite3_get_autocommit(db)) exec(db,"ROLLBACK");
    exec(r,"ROLLBACK");
    return rc;
}

static int load(sqlite3 *db,Snapshot *s,char mac[][13])
{
    sqlite3_stmt *q=NULL;
    int rc=sqlite3_prepare_v2(db,"SELECT device,binding,mac,epoch,seq,up,down,stamp,total "
        "FROM usage_pending",-1,&q,NULL);
    if (rc) return rc;
    int expected=0;
    while ((rc=sqlite3_step(q))==SQLITE_ROW) {
        size_t i=s->count;
        const unsigned char *address=sqlite3_column_text(q,2);
        sqlite3_int64 stamp=sqlite3_column_int64(q,7),total=sqlite3_column_int64(q,8);
        if (i==256 || !address || sqlite3_column_bytes(q,2)!=12 ||
            memchr(address,0,12) || total<1 || total>256 ||
            (i && (stamp!=s->stamp || total!=expected))) {
            rc=SQLITE_CORRUPT;
            break;
        }
        expected=(int)total;
        s->stamp=stamp;
        memcpy(mac[i],address,13);
        s->rows[i]=(Counter){sqlite3_column_int64(q,0),sqlite3_column_int64(q,1),mac[i],
            sqlite3_column_int64(q,3),sqlite3_column_int64(q,4),
            sqlite3_column_int64(q,5),sqlite3_column_int64(q,6)};
        s->count++;
    }
    sqlite3_finalize(q);
    if (rc!=SQLITE_DONE) return rc;
    return s->count==(size_t)expected ? SQLITE_OK : SQLITE_CORRUPT;
}

int usage_drain(sqlite3 *db,sqlite3 *r)
{
    int rc=begin(db,r);
    if (rc) return rc;
    Snapshot s={0};
    char mac[256][13];
    rc=load(db,&s,mac);
    if (!rc && s.count) {
        rc=collector_write(db,r,s.stamp,s.rows,s.count);
        if (!rc) rc=exec(db,"DELETE FROM usage_pending");
    }
    return finish(db,r,rc);
}

static int enqueue(sqlite3 *db,const Snapshot *s)
{
    sqlite3_stmt *q=NULL;
    int rc=sqlite3_prepare_v2(db,"INSERT INTO usage_pending VALUES(?,?,?,?,?,?,?,?,?)",
                              -1,&q,NULL);
    for (size_t i=0;!rc && i<s->count;i++) {
        const Counter *c=&s->rows[i];
        sqlite3_int64 fields[]={c->device,c->binding,0,c->epoch,c->sequence,c->up,
                                c->down,s->stamp,s->count};
        for (int j=0;!rc && j<9;j++)
            rc=j==2 ? sqlite3_bind_text(q,3,c->mac,-1,SQLITE_TRANSIENT)
                    : sqlite3_bind_int64(q,j+1,fields[j]);
        if (!rc) {
            rc=sqlite3_step(q);
            if (rc==SQLITE_DONE) rc=sqlite3_reset(q);
        }
    }
    sqlite3_finalize(q);
    if (rc) return rc;
    /* Never move the global day ahead of an omitted stream. */
    rc=sqlite3_prepare_v2(db,"SELECT device FROM usage_cursor EXCEPT "
        "SELECT device FROM usage_pending LIMIT 1",-1,&q,NULL);
    if (rc) return rc;
    rc=sqlite3_step(q);
    sqlite3_finalize(q);
    if (rc==SQLITE_ROW) return SQLITE_CONSTRAINT;
    return rc==SQLITE_DONE ? SQLITE_OK : rc;
}

int usage_next(sqlite3 *db,sqlite3_int64 now,sqlite3_int64 *due)
{
    if (!db || !due || now<1577836800 || now>=4102444800LL) return SQLITE_RANGE;
    sqlite3_stmt *q=NULL;
    int rc=sqlite3_prepare_v2(db,"SELECT coalesce(max(stamp),0),"
        "EXISTS(SELECT 1 FROM usage_pending) FROM usage_source",-1,&q,NULL);
    if (rc) return rc;
    rc=sqlite3_step(q);
    sqlite3_int64 last=rc==SQLITE_ROW ? sqlite3_column_int64(q,0) : 0;
    int pending=rc==SQLITE_ROW && sqlite3_column_int(q,1);
    sqlite3_finalize(q);
    if (rc!=SQLITE_ROW) return rc;
    if (last<0 || last>now) return SQLITE_RANGE;
    *due=now;
    if (pending || !last) return SQLITE_OK;
    sqlite3_int64 midnight=((last+21600)/86400+1)*86400-21600;
    if (midnight<=now || midnight<=last+300) *due=midnight;
    else if (last+300>now) *due=last+300;
    return SQLITE_OK;
}

static int capture(sqlite3 *db,sqlite3 *r,sqlite3_int64 now,bool force,
                   UsageSource source,void *context,bool *behind)
{
    sqlite3_int64 due;
    int rc=usage_next(db,now,&due);
    if (rc || (!force && due>now)) return rc;
    sqlite3_int64 wanted=due<now ? due : now;
    Snapshot s={0};
    rc=source(context,wanted,&s);
    if (rc) return rc;
    if (s.stamp!=wanted) return SQLITE_NOTFOUND;
    /* Validate using the same registry, cursor and overflow checks as delivery.
     * Persist only the pending batch until a separate atomic acknowledgement. */
    rc=exec(db,"SAVEPOINT preview");
    if (!rc) rc=collector_write(db,r,wanted,s.rows,s.count);
    if (!rc) rc=exec(db,"ROLLBACK TO preview; RELEASE preview");
    if (!rc) rc=enqueue(db,&s);
    *behind=wanted<now;
    return rc;
}

int usage_tick(sqlite3 *db,sqlite3 *r,sqlite3_int64 now,bool force,
               UsageSource source,void *context)
{
    if (!source || now<1577836800 || now>=4102444800LL) return SQLITE_RANGE;
    int rc=usage_drain(db,r);
    if (rc) return rc;
    rc=begin(db,r);
    if (rc) return rc;
    bool behind=false;
    rc=capture(db,r,now,force,source,context,&behind);
    rc=finish(db,r,rc);
    if (!rc) rc=usage_drain(db,r);
    if (!rc && behind) return SQLITE_BUSY;
    return rc;
}

int usage_wait_tick(sqlite3 *db,sqlite3 *r,UsageSource source,void *context)
{
    if (!source || !r) return SQLITE_MISUSE;
    /* On some hosts time() still reports the prior second immediately
     * after an absolute wakeup. Read the same precise clock on both sides. */
    struct timespec stamp;
    if (clock_gettime(CLOCK_REALTIME,&stamp)) return SQLITE_ERROR;
    sqlite3_int64 now=stamp.tv_sec,due;
    int rc=usage_next(db,now,&due);
    if (rc) return rc;
    if (due>now) {
        struct timespec target={.tv_sec=due};
        if ((sqlite3_int64)target.tv_sec!=due) return SQLITE_RANGE;
        int err=clock_nanosleep(CLOCK_REALTIME,TIMER_ABSTIME,&target,NULL);
        if (err) return err==EINTR ? SQLITE_INTERRUPT : SQLITE_ERROR;
    }
    if (clock_gettime(CLOCK_REALTIME,&stamp)) return SQLITE_ERROR;
    return usage_tick(db,r,stamp.tv_sec,false,source,context);
}
