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

typedef struct {
    const TrafficSelection *rows;
    size_t count;
    TrafficImpact result;
    bool hit,kept;
} Preview;

static bool selected(const Preview *p,sqlite3_int64 device,sqlite3_int64 customer)
{
    if (!p->count) return true;
    size_t lo=0,hi=p->count;
    while (lo<hi) {
        size_t mid=lo+(hi-lo)/2;
        if (p->rows[mid].device<device) lo=mid+1;
        else hi=mid;
    }
    return lo<p->count && p->rows[lo].device==device && p->rows[lo].customer==customer;
}

static void complete_day(Preview *p)
{
    if (p->hit) {
        p->result.affected.days_by_customer++;
        if (p->kept) p->result.adjusted_days++;
        else p->result.removed_days++;
    }
    p->hit=p->kept=false;
}

static void measure(Preview *p,sqlite3_int64 dev,sqlite3_int64 owner,int day,
                    uint64_t up,uint64_t down)
{
    if (!selected(p,dev,owner)) {
        p->kept=true;
        return;
    }
    /* Device bytes are bounded by the already checked account residual. */
    HistorySummary *h=&p->result.affected;
    if (!h->device_rows) h->first=day;
    h->last=day;
    h->device_rows++;
    h->up+=up;
    h->down+=down;
    p->hit=true;
}

/* Read account row zero first. Subtract each verified device exactly
 * once. A negative residual or a missing aggregate aborts the transaction. */
static int transfer(sqlite3 *src,sqlite3 *reg,sqlite3 *dst,int today,HistorySummary *h,Preview *preview)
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
            if (preview) complete_day(preview);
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
            if (preview) measure(preview,dev,id,(int)day,(uint64_t)up,(uint64_t)down);
            device_seen=true;
            h->device_rows++;
            left-=up;
            right-=down;
        }
        /* Filter only an offline destination. Rebuild account rows from
         * retained devices after all original aggregates have balanced. */
        bool copy=save && (!preview || (dev && !selected(preview,dev,id)));
        rc=copy ? write_day(save,read) : SQLITE_OK;
    }
    sqlite3_finalize(read);
    sqlite3_finalize(owner);
    sqlite3_finalize(save);
    return rc;
}

static int inspect(sqlite3 *src,sqlite3 *reg,sqlite3 *dst,sqlite3_int64 now,HistorySummary *out,Preview *preview)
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
    if (!rc) rc=transfer(src,reg,dst,today,&summary,preview);
    if (!rc && preview) {
        complete_day(preview);
        preview->result.as_of_day=today;
        preview->result.remaining_up=summary.up-preview->result.affected.up;
        preview->result.remaining_down=summary.down-preview->result.affected.down;
    }
    if (!rc) *out=summary;
    return rc;
}

int history_inspect(sqlite3 *src,sqlite3 *reg,sqlite3_int64 now,HistorySummary *out)
{
    if (!src || !reg || !out || sqlite3_get_autocommit(src) || sqlite3_get_autocommit(reg) ||
        sqlite3_db_readonly(src,"main")!=1 || sqlite3_db_readonly(reg,"main")!=1 ||
        now<1577836800 || now>=4102444800LL) return SQLITE_MISUSE;
    return inspect(src,reg,NULL,now,out,NULL);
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
    if (!rc) rc=inspect(src,reg,dst,now,&summary,NULL);
    if (!rc) rc=exec(dst,"COMMIT");
    if (!sqlite3_get_autocommit(dst)) exec(dst,"ROLLBACK");
    if (!sqlite3_get_autocommit(src)) exec(src,"ROLLBACK");
    if (!sqlite3_get_autocommit(reg)) exec(reg,"ROLLBACK");
    if (!rc) *out=summary;
    return rc;
}

static int scoped(sqlite3 *src,sqlite3 *reg,sqlite3 *dst,sqlite3_int64 now,
                    enum TrafficScope scope,const TrafficSelection *rows,
                    size_t count,TrafficImpact *out)
{
    if (!src || !reg || !out || src==reg || now<1577836800 || now>=4102444800LL ||
        !sqlite3_get_autocommit(src) || !sqlite3_get_autocommit(reg) ||
        sqlite3_db_readonly(src,"main")!=1 || sqlite3_db_readonly(reg,"main")!=1 ||
        (dst && (dst==src || dst==reg || !sqlite3_get_autocommit(dst) ||
                 sqlite3_db_readonly(dst,"main")!=0)) ||
        (scope!=ALL_TRAFFIC && scope!=SELECT_DEVICES) ||
        (scope==ALL_TRAFFIC ? (rows || count) : (!rows || !count || count>256)))
        return SQLITE_MISUSE;
    for (size_t i=0;i<count;i++)
        if (rows[i].device<=0 || rows[i].customer<=0 ||
            (i && rows[i-1].device>=rows[i].device)) return SQLITE_RANGE;
    int rc=exec(reg,"BEGIN");
    sqlite3_stmt *check=NULL;
    if (!rc && count) rc=sqlite3_prepare_v2(reg,
        "SELECT 1 FROM device WHERE id=? AND owner=?",-1,&check,NULL);
    for (size_t i=0;!rc && i<count;i++) {
        rc=sqlite3_bind_int64(check,1,rows[i].device);
        if (!rc) rc=sqlite3_bind_int64(check,2,rows[i].customer);
        if (!rc) {
            int step=sqlite3_step(check);
            if (step!=SQLITE_ROW) rc=step==SQLITE_DONE ? SQLITE_NOTFOUND : step;
        }
        if (!rc) rc=sqlite3_reset(check);
    }
    sqlite3_finalize(check);
    if (!rc) rc=exec(src,"BEGIN");
    Preview p={.rows=rows,.count=count};
    HistorySummary totals={0};
    if (!rc && dst) rc=exec(dst,"PRAGMA synchronous=FULL;BEGIN IMMEDIATE");
    if (!rc) rc=inspect(src,reg,dst,now,&totals,&p);
    if (!rc && dst) {
        rc=exec(dst,"INSERT INTO usage_daily SELECT day,customer,0,sum(up),sum(down) "
                    "FROM usage_daily WHERE device>0 GROUP BY day,customer");
        HistorySummary kept={0};
        if (!rc) rc=inspect(dst,reg,NULL,now,&kept,NULL);
        if (!rc && (kept.device_rows!=totals.device_rows-p.result.affected.device_rows ||
            kept.days_by_customer!=totals.days_by_customer-p.result.removed_days ||
            kept.up!=p.result.remaining_up || kept.down!=p.result.remaining_down))
            rc=SQLITE_CONSTRAINT;
    }
    if (!sqlite3_get_autocommit(src) && exec(src,"ROLLBACK")) rc=SQLITE_ERROR;
    if (!sqlite3_get_autocommit(reg) && exec(reg,"ROLLBACK")) rc=SQLITE_ERROR;
    if (!rc && dst) rc=exec(dst,"COMMIT");
    if (dst && !sqlite3_get_autocommit(dst) && exec(dst,"ROLLBACK")) rc=SQLITE_ERROR;
    if (!rc) *out=p.result;
    return rc;
}

int history_preview(sqlite3 *src,sqlite3 *reg,sqlite3_int64 now,
                    enum TrafficScope scope,const TrafficSelection *rows,
                    size_t count,TrafficImpact *out)
{
    return scoped(src,reg,NULL,now,scope,rows,count,out);
}

#ifdef PAIR_OFFLINE_LAB
int history_retain(sqlite3 *src,sqlite3 *reg,sqlite3 *dst,sqlite3_int64 now,
                    enum TrafficScope scope,const TrafficSelection *rows,
                    size_t count,TrafficImpact *out)
{
    if (!dst) return SQLITE_MISUSE;
    return scoped(src,reg,dst,now,scope,rows,count,out);
}
#endif
