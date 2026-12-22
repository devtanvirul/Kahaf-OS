#define _POSIX_C_SOURCE 200809L
#include "history.h"
#include "scheduler.h"
#include "usage_store.h"
#include <time.h>

static int exec(sqlite3 *db,const char *sql)
{
    return sqlite3_exec(db,sql,NULL,NULL,NULL);
}

static bool present(sqlite3 *db,const char *sql)
{
    sqlite3_stmt *s=NULL;
    if (sqlite3_prepare_v2(db,sql,-1,&s,NULL)) return false;
    bool ok=sqlite3_step(s)==SQLITE_ROW;
    return !sqlite3_finalize(s) && ok;
}

static int write_day(sqlite3_stmt *save,sqlite3_stmt *row)
{
    for (int i=0;i<5;i++) {
        int rc=sqlite3_bind_int64(save,i+1,sqlite3_column_int64(row,i));
        if (rc) return rc;
    }
    int rc=sqlite3_step(save);
    return rc==SQLITE_DONE ? sqlite3_reset(save) : rc;
}

static bool date_ok(int day)
{
    int year=day/10000,month=day/100%100,d=day%100;
    const int length[]={0,31,28,31,30,31,30,31,31,30,31,30,31};
    return year>=2020 && year<=2099 && month>=1 && month<=12 && d>=1 &&
        d<=length[month]+(month==2 && year%4==0);
}

/* Read account row zero first. Subtract each verified device exactly
 * once. A negative residual or a missing aggregate aborts the transaction. */
static int transfer(sqlite3 *src,sqlite3 *reg,sqlite3 *dst,int today,HistorySummary *h)
{
    sqlite3_stmt *read=NULL,*owner=NULL,*save=NULL;
    int rc=sqlite3_prepare_v2(src,"SELECT day,customer,device,up,down FROM usage_daily "
                              "ORDER BY day,customer,device",-1,&read,NULL);
    if (!rc) rc=sqlite3_prepare_v2(reg,"SELECT 1 FROM device JOIN customer ON customer.id=device.owner "
                                   "WHERE device.id=? AND device.owner=?",-1,&owner,NULL);
    if (!rc && dst) rc=sqlite3_prepare_v2(dst,"INSERT INTO usage_daily VALUES(?,?,?,?,?)",-1,&save,NULL);
    sqlite3_int64 account=0,left=0,right=0;
    bool device_seen=false;
    while (!rc) {
        int step=sqlite3_step(read);
        if (step==SQLITE_DONE) {
            if (left || right || (account && !device_seen)) rc=SQLITE_CONSTRAINT;
            break;
        }
        if (step!=SQLITE_ROW) { rc=step; break; }
        sqlite3_int64 day=sqlite3_column_int64(read,0),id=sqlite3_column_int64(read,1),
            dev=sqlite3_column_int64(read,2),up=sqlite3_column_int64(read,3),
            down=sqlite3_column_int64(read,4);
        rc=SQLITE_CONSTRAINT;
        if (day<20200101 || day>today || !date_ok((int)day) || id<=0 || dev<0 || up<0 || down<0)
            break;
        if (!dev) {
            if (left || right || (account && !device_seen) ||
                UINT64_MAX-h->up<(uint64_t)up || UINT64_MAX-h->down<(uint64_t)down) break;
            if (!account) h->first=(int)day;
            account=id;
            h->last=(int)day;
            h->up+=(uint64_t)up;
            h->down+=(uint64_t)down;
            h->days_by_customer++;
            left=up;
            right=down;
            device_seen=false;
        } else {
            if (day!=h->last || id!=account || up>left || down>right ||
                sqlite3_bind_int64(owner,1,dev) || sqlite3_bind_int64(owner,2,id) ||
                sqlite3_step(owner)!=SQLITE_ROW || sqlite3_reset(owner)) break;
            device_seen=true;
            h->device_rows++;
            left-=up;
            right-=down;
        }
        rc=save ? write_day(save,read) : SQLITE_OK;
    }
    sqlite3_finalize(read);
    sqlite3_finalize(owner);
    sqlite3_finalize(save);
    return rc;
}

static int inspect(sqlite3 *src,sqlite3 *reg,sqlite3 *dst,sqlite3_int64 now,HistorySummary *out)
{
    int rc=SQLITE_OK;
    time_t local=now+21600;
    struct tm t;
    if (!gmtime_r(&local,&t)) return SQLITE_RANGE;
    int today=(t.tm_year+1900)*10000+(t.tm_mon+1)*100+t.tm_mday;
    if (!rc && (!present(reg,"SELECT 1 FROM pragma_application_id,pragma_user_version,pragma_journal_mode "
                         "WHERE application_id=1262572358 AND user_version=2 AND journal_mode='delete'") ||
        !usage_current(src) || (dst && !usage_current(dst)) ||
        !present(src,"SELECT 1 FROM pragma_integrity_check WHERE integrity_check='ok'") ||
        (dst && !present(dst,"SELECT 1 WHERE NOT EXISTS(SELECT 1 FROM usage_daily) AND NOT EXISTS("
                     "SELECT 1 FROM usage_cursor) AND NOT EXISTS(SELECT 1 FROM usage_source) AND "
                     "NOT EXISTS(SELECT 1 FROM usage_pending) AND NOT EXISTS(SELECT 1 FROM usage_retired)"))))
        rc=SQLITE_CONSTRAINT;
    if (!rc) {
        sqlite3_stmt *clock=NULL;
        rc=sqlite3_prepare_v2(src,"SELECT 1 FROM usage_source WHERE stamp<=0 OR stamp>? LIMIT 1",-1,&clock,NULL);
        if (!rc) rc=sqlite3_bind_int64(clock,1,now);
        if (!rc && sqlite3_step(clock)!=SQLITE_DONE) rc=SQLITE_CONSTRAINT;
        sqlite3_finalize(clock);
    }
    UsageStatus status={0};
    if (!rc) rc=usage_status(src,now,&status);
    if (!rc && (status.pending || status.closing || status.incomplete || status.overdue_day))
        rc=SQLITE_CONSTRAINT;
    HistorySummary summary={0};
    if (!rc) rc=transfer(src,reg,dst,today,&summary);
    if (!rc) *out=summary;
    return rc;
}

int history_inspect(sqlite3 *src,sqlite3 *reg,sqlite3_int64 now,HistorySummary *out)
{
    if (!src || !reg || !out || sqlite3_get_autocommit(src) || sqlite3_get_autocommit(reg) ||
        sqlite3_db_readonly(src,"main")!=1 || sqlite3_db_readonly(reg,"main")!=1 ||
        now<1577836800 || now>=4102444800LL) return SQLITE_MISUSE;
    return inspect(src,reg,NULL,now,out);
}

int history_copy(sqlite3 *src,sqlite3 *reg,sqlite3 *dst,sqlite3_int64 now,HistorySummary *out)
{
    if (!src || !reg || !dst || !out || src==reg || src==dst || reg==dst ||
        !sqlite3_get_autocommit(src) || !sqlite3_get_autocommit(reg) || !sqlite3_get_autocommit(dst) ||
        sqlite3_db_readonly(src,"main")!=1 || sqlite3_db_readonly(reg,"main")!=1 ||
        sqlite3_db_readonly(dst,"main")!=0 || now<1577836800 || now>=4102444800LL)
        return SQLITE_MISUSE;
    int rc=exec(reg,"BEGIN");
    if (!rc) rc=exec(src,"BEGIN");
    if (!rc) rc=exec(dst,"PRAGMA synchronous=FULL;BEGIN IMMEDIATE");
    HistorySummary summary={0};
    if (!rc) rc=inspect(src,reg,dst,now,&summary);
    if (!rc) rc=exec(dst,"COMMIT");
    if (!sqlite3_get_autocommit(dst)) exec(dst,"ROLLBACK");
    if (!sqlite3_get_autocommit(src)) exec(src,"ROLLBACK");
    if (!sqlite3_get_autocommit(reg)) exec(reg,"ROLLBACK");
    if (!rc) *out=summary;
    return rc;
}
