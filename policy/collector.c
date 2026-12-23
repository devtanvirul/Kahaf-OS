#define _POSIX_C_SOURCE 200809L
#include "collector_internal.h"
#include "rollup_internal.h"
#include <time.h>

static int exec(sqlite3 *db,const char *sql)
{
    return sqlite3_exec(db,sql,NULL,NULL,NULL);
}

/* Only device changes advance the binding. An unrelated profile edit must
 * not invalidate a running counter. The read lock spans the ledger commit. */
static const char lookup[]=
    "SELECT d.owner FROM device d JOIN customer c ON c.id=d.owner "
    "JOIN audit a ON a.owner=d.owner AND a.device_id=d.id "
    "WHERE d.id=?1 AND a.new_mac=?2 AND a.version=?3 AND a.day<=?4 "
    /* Only a batch validated at capture may use its original audit record.
     * The registry never reassigns a device ID to another customer. */
    "AND (?5 OR (d.mac=?2 AND c.retired=0 AND a.version=("
    "SELECT max(version) FROM audit WHERE owner=d.owner AND device_id=d.id))) "
    "AND (SELECT application_id FROM pragma_application_id)=1262572358 "
    "AND (SELECT user_version FROM pragma_user_version)=2 "
    "AND (SELECT journal_mode FROM pragma_journal_mode)='delete'";

static int stage(sqlite3_stmt *owner,sqlite3_stmt *last,sqlite3_stmt *save,
                 const Counter *c,sqlite3_int64 end,int day,DeviceReading *out)
{
    if (c->device<=0 || c->binding<=0 || !c->mac || !c->epoch ||
        c->epoch>INT64_MAX || !c->sequence || c->sequence>INT64_MAX)
        return SQLITE_RANGE;
    int rc=sqlite3_bind_int64(owner,1,c->device);
    if (!rc) rc=sqlite3_bind_text(owner,2,c->mac,-1,SQLITE_TRANSIENT);
    if (!rc) rc=sqlite3_bind_int64(owner,3,c->binding);
    if (!rc) rc=sqlite3_bind_int(owner,4,day);
    if (rc) return rc;
    rc=sqlite3_step(owner);
    if (rc!=SQLITE_ROW) return rc==SQLITE_DONE ? SQLITE_CONSTRAINT : rc;
    sqlite3_int64 customer=sqlite3_column_int64(owner,0);
    rc=sqlite3_reset(owner);
    if (rc) return rc;
    *out=(DeviceReading){c->device,{customer,c->epoch,c->sequence,c->up,c->down}};

    rc=sqlite3_bind_int64(last,1,c->device);
    if (rc) return rc;
    rc=sqlite3_step(last);
    uint64_t epoch=0;
    if (rc==SQLITE_ROW) {
        epoch=sqlite3_column_int64(last,0);
        uint64_t seq=sqlite3_column_int64(last,1);
        sqlite3_int64 binding=sqlite3_column_int64(last,2);
        sqlite3_int64 prior=sqlite3_column_int64(last,3);
        if (!binding || end<prior || c->binding<binding) return SQLITE_CONSTRAINT;
        if (c->epoch==epoch) {
            /* A half-open interval [prior,end) must stay on one Dhaka day.
             * The sample exactly at midnight closes the previous day. */
            if (binding!=c->binding || ((seq==c->sequence)!=(end==prior)) ||
                (end>prior && (prior+21600)/86400!=(end+21599)/86400))
                return SQLITE_CONSTRAINT;
        }
    } else if (rc!=SQLITE_DONE) return rc;
    rc=sqlite3_reset(last);
    if (rc) return rc;
    if (epoch!=c->epoch && (c->epoch!=epoch+1 || c->sequence!=1 || c->up || c->down))
        return SQLITE_CONSTRAINT;

    rc=sqlite3_bind_int64(save,1,c->device);
    if (!rc) rc=sqlite3_bind_int64(save,2,c->binding);
    if (!rc) rc=sqlite3_bind_int64(save,3,end);
    if (rc) return rc;
    rc=sqlite3_step(save);
    return rc==SQLITE_DONE ? sqlite3_reset(save) : rc;
}

int collector_schema(sqlite3 *ledger)
{
    return exec(ledger,
        "CREATE TABLE IF NOT EXISTS usage_source(device INTEGER PRIMARY KEY,"
        "binding INTEGER NOT NULL,stamp INTEGER NOT NULL) STRICT");
}

int collector_write(sqlite3 *ledger,sqlite3 *registry,sqlite3_int64 end,
                    const Counter *batch,size_t count,enum BindingCheck check)
{
    if (!count || count>USAGE_BATCH || sqlite3_get_autocommit(ledger) ||
        sqlite3_get_autocommit(registry)) return SQLITE_MISUSE;
    /* Fixed UTC+06 for the modern lab window. Independent of host TZ. */
    if (end<1577836800 || end>=4102444800LL) return SQLITE_RANGE;
    time_t local=end+21599;
    struct tm t;
    if ((sqlite3_int64)local!=end+21599 || !gmtime_r(&local,&t)) return SQLITE_RANGE;
    int day=(t.tm_year+1900)*10000+(t.tm_mon+1)*100+t.tm_mday;
    DeviceReading rows[USAGE_BATCH];
    sqlite3_stmt *owner=NULL,*last=NULL,*save=NULL;
    int rc=collector_schema(ledger);
    if (!rc) rc=sqlite3_prepare_v2(registry,lookup,-1,&owner,NULL);
    if (!rc) rc=sqlite3_bind_int(owner,5,check==QUEUED_BINDING);
    if (!rc) rc=sqlite3_prepare_v2(ledger,
        "SELECT epoch,seq,binding,stamp FROM usage_cursor LEFT JOIN usage_source USING(device)"
        " WHERE device=?",-1,&last,NULL);
    if (!rc) rc=sqlite3_prepare_v2(ledger,
        "INSERT INTO usage_source VALUES(?,?,?) ON CONFLICT(device) DO UPDATE SET "
        "binding=excluded.binding,stamp=excluded.stamp",-1,&save,NULL);
    for (size_t i=0;!rc && i<count;i++)
        rc=stage(owner,last,save,&batch[i],end,day,&rows[i]);
    sqlite3_finalize(save);
    sqlite3_finalize(last);
    sqlite3_finalize(owner);
    if (!rc) rc=rollup_write(ledger,day,rows,count);
    return rc;
}

int collect_usage(sqlite3 *ledger,sqlite3 *registry,sqlite3_int64 end,
                  const Counter *batch,size_t count)
{
    if (!ledger || !registry || !batch || !count || count>USAGE_BATCH ||
        !sqlite3_get_autocommit(ledger) || !sqlite3_get_autocommit(registry) ||
        sqlite3_db_readonly(registry,"main")!=1) return SQLITE_MISUSE;
    int rc=exec(registry,"BEGIN");
    if (rc) return rc;
    rc=exec(ledger,"BEGIN IMMEDIATE");
    if (!rc) rc=collector_write(ledger,registry,end,batch,count,CURRENT_BINDING);
    if (!rc) rc=exec(ledger,"COMMIT");
    if (rc && !sqlite3_get_autocommit(ledger)) exec(ledger,"ROLLBACK");
    exec(registry,"ROLLBACK");
    return rc;
}
