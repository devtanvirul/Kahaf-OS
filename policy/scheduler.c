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
        "CREATE INDEX IF NOT EXISTS usage_by_customer ON usage_cursor(customer,device);"
        /* 0 awaiting delivery, 1 final reading committed, 2 final reading missing */
        "CREATE TABLE IF NOT EXISTS usage_retired(device INTEGER PRIMARY KEY,"
        "state INTEGER NOT NULL CHECK(state IN (0,1,2))) STRICT;"
        "CREATE TABLE IF NOT EXISTS usage_pending("
        "device INTEGER PRIMARY KEY,binding INTEGER NOT NULL,mac TEXT NOT NULL,"
        "epoch INTEGER NOT NULL,seq INTEGER NOT NULL,up INTEGER NOT NULL,"
        "down INTEGER NOT NULL,stamp INTEGER NOT NULL,total INTEGER NOT NULL) STRICT;"
        /* A Dhaka day on which part of a device's traffic was not observed. */
        "CREATE TABLE IF NOT EXISTS usage_gap(device INTEGER NOT NULL,day INTEGER NOT NULL,"
        "PRIMARY KEY(device,day)) STRICT, WITHOUT ROWID;");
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
        if (i==USAGE_BATCH || !address || sqlite3_column_bytes(q,2)!=12 ||
            memchr(address,0,12) || total<1 || total>USAGE_BATCH ||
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
    char mac[USAGE_BATCH][13];
    rc=load(db,&s,mac);
    if (!rc && s.count) {
        rc=collector_write(db,r,s.stamp,s.rows,s.count,QUEUED_BINDING);
        if (!rc) rc=exec(db,
            "UPDATE usage_retired SET state=1 WHERE state=0 "
            "AND device IN (SELECT device FROM usage_pending);"
            "DELETE FROM usage_pending");
    }
    if (!rc) {
        sqlite3_stmt *q=NULL;
        rc=sqlite3_prepare_v2(db,"SELECT 1 FROM usage_retired WHERE state=0 LIMIT 1",-1,&q,NULL);
        if (!rc) {
            rc=sqlite3_step(q);
            if (rc==SQLITE_ROW) rc=SQLITE_CORRUPT;
            else if (rc==SQLITE_DONE) rc=SQLITE_OK;
        }
        sqlite3_finalize(q);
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
    rc=sqlite3_prepare_v2(db,
        "SELECT device FROM usage_cursor EXCEPT SELECT device FROM usage_retired "
        "EXCEPT SELECT device FROM usage_pending UNION ALL "
        "SELECT device FROM usage_pending JOIN usage_retired USING(device) LIMIT 1",
        -1,&q,NULL);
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
        "EXISTS(SELECT 1 FROM usage_pending) FROM usage_source "
        "WHERE device NOT IN (SELECT device FROM usage_retired)",-1,&q,NULL);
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
                   UsageSource source,void *context,bool *behind,
                   sqlite3_int64 device,sqlite3_int64 binding)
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
    if (!rc) rc=collector_write(db,r,wanted,s.rows,s.count,CURRENT_BINDING);
    if (!rc) rc=exec(db,"ROLLBACK TO preview; RELEASE preview");
    if (!rc) rc=enqueue(db,&s);
    if (!rc && device && wanted==now) {
        /* Queue the closing intent with the complete batch. A fresh epoch
         * cannot stand in for a last reading from the previous counter. */
        sqlite3_stmt *q=NULL;
        rc=sqlite3_prepare_v2(db,
            "INSERT INTO usage_retired SELECT p.device,0 FROM usage_pending p "
            "JOIN usage_source s USING(device) JOIN usage_cursor c USING(device) "
            "WHERE p.device=? AND p.binding=? AND p.binding=s.binding AND p.epoch=c.epoch",
            -1,&q,NULL);
        if (!rc) rc=sqlite3_bind_int64(q,1,device);
        if (!rc) rc=sqlite3_bind_int64(q,2,binding);
        if (!rc) {
            rc=sqlite3_step(q);
            if (rc==SQLITE_DONE) rc=sqlite3_changes(db)==1 ? SQLITE_OK : SQLITE_CONSTRAINT;
        }
        sqlite3_finalize(q);
    }
    *behind=wanted<now;
    return rc;
}

static int local_day(sqlite3_int64 utc)
{
    time_t local=utc+21600;
    struct tm t;
    if ((sqlite3_int64)local!=utc+21600 || !gmtime_r(&local,&t)) return 0;
    return (t.tm_year+1900)*10000+(t.tm_mon+1)*100+t.tm_mday;
}

/* A new epoch starts at zero, so everything since the last reading is lost.
 * Mark the first and last affected days. Days in between have no row at all. */
static int gaps(sqlite3 *db,const Snapshot *s)
{
    sqlite3_stmt *last=NULL,*save=NULL;
    int rc=sqlite3_prepare_v2(db,"SELECT stamp FROM usage_source WHERE device=?",-1,&last,NULL);
    if (!rc) rc=sqlite3_prepare_v2(db,"INSERT INTO usage_gap VALUES(?,?) ON CONFLICT DO NOTHING",
                                   -1,&save,NULL);
    for (size_t i=0;!rc && i<s->count;i++) {
        if (s->rows[i].sequence!=1) continue;
        int days[]={0,local_day(s->stamp-1)};
        rc=sqlite3_bind_int64(last,1,s->rows[i].device);
        if (!rc) {
            rc=sqlite3_step(last);
            if (rc==SQLITE_ROW) {
                sqlite3_int64 prior=sqlite3_column_int64(last,0);
                /* An exact retry of a stored baseline adds no new gap. */
                days[0]=prior==s->stamp ? days[1] : local_day(prior);
            }
            if (rc==SQLITE_ROW || rc==SQLITE_DONE) rc=sqlite3_reset(last);
        }
        for (int k=0;!rc && k<2;k++) {
            if (!days[k]) continue;
            rc=sqlite3_bind_int64(save,1,s->rows[i].device);
            if (!rc) rc=sqlite3_bind_int(save,2,days[k]);
            if (!rc) rc=sqlite3_step(save);
            if (rc==SQLITE_DONE) rc=sqlite3_reset(save);
        }
    }
    sqlite3_finalize(last);
    sqlite3_finalize(save);
    return rc;
}

/* Only a stream that the registry can no longer support may be left out.
 * Its cursor and history stay as they are and later show as overdue. */
static int omitted(sqlite3 *db,sqlite3 *r,const Snapshot *s)
{
    sqlite3_stmt *active=NULL,*bound=NULL;
    int rc=sqlite3_prepare_v2(db,"SELECT device,customer,binding FROM usage_cursor "
        "JOIN usage_source USING(device) WHERE device NOT IN (SELECT device FROM usage_retired)",
        -1,&active,NULL);
    if (!rc) rc=sqlite3_prepare_v2(r,
        "SELECT 1 FROM device d JOIN customer c ON c.id=d.owner JOIN audit a ON a.owner=d.owner "
        "AND a.version=(SELECT max(version) FROM audit WHERE owner=d.owner AND device_id=d.id) "
        "WHERE d.id=?1 AND d.owner=?2 AND a.version>=?3 AND a.day<=?4 "
        "AND a.new_mac=d.mac AND c.retired=0",-1,&bound,NULL);
    if (!rc) rc=sqlite3_bind_int(bound,4,local_day(s->stamp-1));
    while (!rc && (rc=sqlite3_step(active))==SQLITE_ROW) {
        sqlite3_int64 id=sqlite3_column_int64(active,0);
        size_t i=0;
        while (i<s->count && s->rows[i].device!=id) i++;
        rc=SQLITE_OK;
        if (i<s->count) continue;
        for (int k=0;!rc && k<3;k++) rc=sqlite3_bind_int64(bound,k+1,sqlite3_column_int64(active,k));
        if (!rc) rc=sqlite3_step(bound);
        if (rc==SQLITE_ROW) rc=SQLITE_CONSTRAINT;
        else if (rc==SQLITE_DONE) rc=sqlite3_reset(bound);
    }
    sqlite3_finalize(active);
    sqlite3_finalize(bound);
    return rc==SQLITE_DONE ? SQLITE_OK : rc;
}

int usage_commit(sqlite3 *db,sqlite3 *r,const Snapshot *s)
{
    if (!s || s->stamp<1577836801 || s->stamp>=4102444800LL) return SQLITE_RANGE;
    int rc=begin(db,r);
    if (rc) return rc;
    sqlite3_stmt *q=NULL;
    rc=sqlite3_prepare_v2(db,"SELECT device FROM usage_pending UNION ALL "
        "SELECT device FROM usage_retired WHERE device=?",-1,&q,NULL);
    for (size_t i=0;!rc && i<s->count;i++) {
        rc=sqlite3_bind_int64(q,1,s->rows[i].device);
        if (!rc) rc=sqlite3_step(q);
        if (rc==SQLITE_ROW) rc=SQLITE_CONSTRAINT;
        else if (rc==SQLITE_DONE) rc=sqlite3_reset(q);
    }
    sqlite3_finalize(q);
    if (!rc) rc=gaps(db,s);
    if (!rc) rc=collector_write(db,r,s->stamp,s->rows,s->count,CURRENT_BINDING);
    if (!rc) rc=omitted(db,r,s);
    return finish(db,r,rc);
}

static int tick(sqlite3 *db,sqlite3 *r,sqlite3_int64 now,bool force,
                UsageSource source,void *context,sqlite3_int64 device,sqlite3_int64 binding)
{
    if (!source || now<1577836800 || now>=4102444800LL) return SQLITE_RANGE;
    int rc=usage_drain(db,r);
    if (rc) return rc;
    rc=begin(db,r);
    if (rc) return rc;
    bool behind=false;
    rc=capture(db,r,now,force,source,context,&behind,device,binding);
    rc=finish(db,r,rc);
    if (!rc) rc=usage_drain(db,r);
    if (!rc && behind) return SQLITE_BUSY;
    return rc;
}

int usage_tick(sqlite3 *db,sqlite3 *r,sqlite3_int64 now,bool force,
               UsageSource source,void *context)
{
    return tick(db,r,now,force,source,context,0,0);
}

int usage_finalize(sqlite3 *db,sqlite3 *r,sqlite3_int64 now,sqlite3_int64 device,
                   sqlite3_int64 binding,UsageSource source,void *context)
{
    if (device<=0 || binding<=0) return SQLITE_RANGE;
    return tick(db,r,now,true,source,context,device,binding);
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

int usage_retire_detached(sqlite3 *db,sqlite3 *r,sqlite3_int64 device)
{
    if (device<=0) return SQLITE_RANGE;
    int rc=usage_drain(db,r);
    if (rc) return rc;
    rc=begin(db,r);
    if (rc) return rc;
    sqlite3_stmt *q=NULL,*check=NULL;
    rc=sqlite3_prepare_v2(db,
        "SELECT customer,binding FROM usage_cursor JOIN usage_source USING(device) "
        "WHERE device=? AND NOT EXISTS(SELECT 1 FROM usage_pending)",-1,&q,NULL);
    if (!rc) rc=sqlite3_bind_int64(q,1,device);
    if (!rc) {
        rc=sqlite3_step(q);
        if (rc==SQLITE_DONE) rc=SQLITE_NOTFOUND;
        else if (rc==SQLITE_ROW) rc=SQLITE_OK;
    }
    /* Only registry detach/retire clears the current MAC. Missing devices,
     * copied MACs and a live replacement are insufficient evidence. */
    if (!rc) rc=sqlite3_prepare_v2(r,
        "SELECT 1 FROM device d JOIN audit a ON a.device_id=d.id AND a.owner=d.owner "
        "WHERE d.id=?1 AND d.owner=?2 AND a.version=?3 AND a.new_mac IS NOT NULL "
        "AND d.mac IS NULL AND (SELECT application_id FROM pragma_application_id)=1262572358 "
        "AND (SELECT user_version FROM pragma_user_version)=2 "
        "AND (SELECT journal_mode FROM pragma_journal_mode)='delete'",-1,&check,NULL);
    if (!rc) rc=sqlite3_bind_int64(check,1,device);
    if (!rc) rc=sqlite3_bind_int64(check,2,sqlite3_column_int64(q,0));
    if (!rc) rc=sqlite3_bind_int64(check,3,sqlite3_column_int64(q,1));
    if (!rc) {
        rc=sqlite3_step(check);
        if (rc==SQLITE_DONE) rc=SQLITE_CONSTRAINT;
        else if (rc==SQLITE_ROW) rc=SQLITE_OK;
    }
    sqlite3_finalize(q);
    sqlite3_finalize(check);
    if (!rc) {
        rc=sqlite3_prepare_v2(db,"INSERT INTO usage_retired VALUES(?,2) "
            "ON CONFLICT(device) DO NOTHING",-1,&q,NULL);
        if (!rc) rc=sqlite3_bind_int64(q,1,device);
        if (!rc) rc=sqlite3_step(q);
        if (rc==SQLITE_DONE) rc=SQLITE_OK;
        sqlite3_finalize(q);
    }
    return finish(db,r,rc);
}

int usage_status(sqlite3 *db,sqlite3_int64 now,UsageStatus *out)
{
    if (!db || !out || now<1577836800 || now>=4102444800LL) return SQLITE_RANGE;
    sqlite3_stmt *q=NULL;
    int rc=sqlite3_prepare_v2(db,
        "SELECT (SELECT count(*) FROM usage_pending),"
        "(SELECT count(*) FROM usage_retired WHERE state=0),"
        "(SELECT count(*) FROM usage_retired WHERE state=1),"
        "(SELECT count(*) FROM usage_retired WHERE state=2),"
        "coalesce(min(((stamp+21600)/86400+1)*86400-21600),0) "
        "FROM (SELECT device,stamp FROM usage_source WHERE device NOT IN "
        "(SELECT device FROM usage_pending) UNION ALL SELECT device,stamp FROM usage_pending) "
        "WHERE device NOT IN (SELECT device FROM usage_retired)",-1,&q,NULL);
    if (rc) return rc;
    rc=sqlite3_step(q);
    if (rc==SQLITE_ROW) {
        UsageStatus status={sqlite3_column_int(q,0),sqlite3_column_int(q,1),
                            sqlite3_column_int(q,2),sqlite3_column_int(q,3),0,0};
        sqlite3_int64 boundary=sqlite3_column_int64(q,4);
        rc=SQLITE_OK;
        if (boundary && boundary<now) {
            time_t local=boundary+21599;
            struct tm t;
            if (!gmtime_r(&local,&t)) rc=SQLITE_RANGE;
            else {
                status.boundary=boundary;
                status.overdue_day=(t.tm_year+1900)*10000+(t.tm_mon+1)*100+t.tm_mday;
            }
        }
        if (!rc) *out=status;
    }
    sqlite3_finalize(q);
    return rc;
}

int usage_closure(sqlite3 *db,sqlite3_int64 device,UsageClosure *out)
{
    if (!db || !out || device<=0) return SQLITE_MISUSE;
    sqlite3_stmt *q=NULL;
    int rc=sqlite3_prepare_v2(db,
        "SELECT state,customer,s.binding,s.stamp FROM usage_retired "
        "JOIN usage_cursor USING(device) JOIN usage_source s USING(device) WHERE device=?",
        -1,&q,NULL);
    if (!rc) rc=sqlite3_bind_int64(q,1,device);
    if (!rc) {
        rc=sqlite3_step(q);
        if (rc==SQLITE_DONE) rc=SQLITE_NOTFOUND;
        else if (rc==SQLITE_ROW) {
            *out=(UsageClosure){sqlite3_column_int(q,0),sqlite3_column_int64(q,1),
                sqlite3_column_int64(q,2),sqlite3_column_int64(q,3)};
            rc=SQLITE_OK;
        }
    }
    sqlite3_finalize(q);
    return rc;
}
