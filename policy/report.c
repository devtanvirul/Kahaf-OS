#define _POSIX_C_SOURCE 200809L
#include "report_internal.h"
#include "scheduler.h"
#include <time.h>

#define DAY 86400
#define DHAKA 21600

/* Match v7.3 span(). Find the calendar start before applying month offsets
 * so the 29th through 31st cannot roll into another month. */
static int bounds(sqlite3 *db,sqlite3_int64 now,enum ReportPeriod mode,int offset,
                  sqlite3_int64 *start,sqlite3_int64 *stop)
{
    const char *align[]={"start of day","weekday 0","start of month","start of year"};
    const char *unit[]={" days"," days"," months"," years"};
    sqlite3_stmt *q=NULL;
    int rc=sqlite3_prepare_v2(db,
        "WITH period(d) AS (SELECT date(?1,'unixepoch','+6 hours',?2,?3,?4||?5)) "
        "SELECT strftime('%s',d),strftime('%s',d,?6||?5) FROM period",-1,&q,NULL);
    int step=mode==REPORT_WEEK ? 7 : 1;
    if (!rc) rc=sqlite3_bind_int64(q,1,now);
    if (!rc) rc=sqlite3_bind_text(q,2,align[mode],-1,SQLITE_STATIC);
    if (!rc) rc=sqlite3_bind_text(q,3,mode==REPORT_WEEK ? "-6 days" : "0 days",-1,SQLITE_STATIC);
    if (!rc) rc=sqlite3_bind_int(q,4,step*offset);
    if (!rc) rc=sqlite3_bind_text(q,5,unit[mode],-1,SQLITE_STATIC);
    if (!rc) rc=sqlite3_bind_int(q,6,step);
    if (!rc) {
        rc=sqlite3_step(q);
        if (rc==SQLITE_ROW) {
            *start=sqlite3_column_int64(q,0);
            *stop=sqlite3_column_int64(q,1);
            rc=*start>=1577664000 && *stop>*start && *stop-*start<=366*DAY
                ? SQLITE_OK : SQLITE_RANGE;
        }
    }
    sqlite3_finalize(q);
    return rc;
}

static int date_key(sqlite3_int64 local)
{
    time_t stamp=local;
    struct tm day;
    if ((sqlite3_int64)stamp!=local || !gmtime_r(&stamp,&day)) return 0;
    return (day.tm_year+1900)*10000+(day.tm_mon+1)*100+day.tm_mday;
}

static int add(UsageBucket *b,uint64_t up,uint64_t down)
{
    if (up>UINT64_MAX-b->total || down>UINT64_MAX-b->total-up) return SQLITE_TOOBIG;
    b->up+=up;
    b->down+=down;
    b->total+=up+down;
    b->recorded++;
    return SQLITE_OK;
}

/* One exact primary-key lookup per elapsed day. Never combine the device
 * rows with the already aggregated account row. */
static int daily(sqlite3 *db,sqlite3_int64 customer,sqlite3_int64 device,
                 sqlite3_int64 now,sqlite3_int64 start,sqlite3_int64 stop,
                 enum ReportPeriod mode,UsageReport *report)
{
    sqlite3_stmt *q=NULL;
    const char *all="SELECT sum(up),sum(down) FROM usage_daily "
        "WHERE day=?1 AND device=?3 AND ?2<0 GROUP BY day";
    int rc=sqlite3_prepare_v2(db,customer==REPORT_EVERYONE ? all : "SELECT up,down FROM usage_daily "
        "WHERE day=?1 AND customer=?2 AND device=?3",-1,&q,NULL);
    if (!rc) rc=sqlite3_bind_int64(q,2,customer);
    if (!rc) rc=sqlite3_bind_int64(q,3,device);
    for (sqlite3_int64 d=start;!rc && d<stop;d+=DAY) {
        int key=date_key(d);
        if (!key) { rc=SQLITE_RANGE; break; }
        int i=mode==REPORT_YEAR ? key/100%100-1 : (int)((d-start)/DAY);
        if (i<0 || i>=31) { rc=SQLITE_RANGE; break; }
        UsageBucket *b=&report->buckets[i];
        report->count=i+1;
        if (!b->first) b->first=key;
        b->last=key;
        if (d>now+DHAKA) continue;
        b->elapsed++;
        report->period.elapsed++;
        if (d+DAY>now+DHAKA) b->flags|=REPORT_IN_PROGRESS;
        rc=sqlite3_bind_int(q,1,key);
        if (rc) break;
        rc=sqlite3_step(q);
        if (rc==SQLITE_DONE) {
            b->flags|=REPORT_UNRECORDED;
            rc=SQLITE_OK;
        } else if (rc==SQLITE_ROW) {
            sqlite3_int64 up=sqlite3_column_int64(q,0),down=sqlite3_column_int64(q,1);
            rc=up<0 || down<0 ? SQLITE_CORRUPT : add(b,up,down);
            if (!rc) rc=add(&report->period,up,down);
        }
        if (!rc) rc=sqlite3_reset(q);
    }
    sqlite3_finalize(q);
    return rc;
}

static void mark(UsageReport *report,int first,int last,unsigned flag)
{
    for (int i=0;i<report->count;i++) {
        UsageBucket *b=&report->buckets[i];
        if (b->last>=first && b->first<=last) b->flags|=flag;
    }
}

static int evidence(sqlite3 *db,sqlite3_int64 customer,sqlite3_int64 device,
                    sqlite3_int64 now,UsageReport *report)
{
    sqlite3_stmt *q=NULL;
    int rc=sqlite3_prepare_v2(db,
        "SELECT s.stamp,r.state,p.stamp FROM usage_cursor c "
        "JOIN usage_source s USING(device) LEFT JOIN usage_retired r USING(device) "
        "LEFT JOIN usage_pending p USING(device) "
        "WHERE (?1<0 OR c.customer=?1) AND c.device BETWEEN ?2 AND ?3",-1,&q,NULL);
    if (!rc) rc=sqlite3_bind_int64(q,1,customer);
    if (!rc) rc=sqlite3_bind_int64(q,2,device);
    if (!rc) rc=sqlite3_bind_int64(q,3,device ? device : INT64_MAX);
    while (!rc && (rc=sqlite3_step(q))==SQLITE_ROW) {
        sqlite3_int64 stamp=sqlite3_column_int64(q,0);
        if (stamp<1577836800 || stamp>=4102444800LL) { rc=SQLITE_CORRUPT; break; }
        int state=sqlite3_column_type(q,1)==SQLITE_NULL ? -1 : sqlite3_column_int(q,1);
        if (sqlite3_column_type(q,2)!=SQLITE_NULL) {
            sqlite3_int64 pending=sqlite3_column_int64(q,2);
            if (pending<stamp || pending>=4102444800LL) { rc=SQLITE_CORRUPT; break; }
            stamp=pending;
            int day=date_key(stamp+DHAKA-1);
            mark(report,day,day,REPORT_PENDING);
        }
        if (state==USAGE_INCOMPLETE) {
            int day=date_key(stamp+DHAKA);
            mark(report,day,day,REPORT_INCOMPLETE);
        } else if (state<0 && (stamp+DHAKA)/DAY<(now+DHAKA-1)/DAY) {
            int first=date_key(stamp+DHAKA);
            int last=date_key(((now+DHAKA-1)/DAY)*DAY-1);
            mark(report,first,last,REPORT_OVERDUE);
        }
        rc=SQLITE_OK;
    }
    sqlite3_finalize(q);
    if (rc!=SQLITE_DONE) return rc;
    rc=sqlite3_prepare_v2(db,"SELECT DISTINCT g.day FROM usage_cursor c JOIN usage_gap g USING(device) "
        "WHERE (?1<0 OR c.customer=?1) AND c.device BETWEEN ?2 AND ?3 AND g.day BETWEEN ?4 AND ?5",-1,&q,NULL);
    if (!rc) rc=sqlite3_bind_int64(q,1,customer);
    if (!rc) rc=sqlite3_bind_int64(q,2,device);
    if (!rc) rc=sqlite3_bind_int64(q,3,device ? device : INT64_MAX);
    if (!rc) rc=sqlite3_bind_int(q,4,report->buckets[0].first);
    if (!rc) rc=sqlite3_bind_int(q,5,report->buckets[report->count-1].last);
    while (!rc && (rc=sqlite3_step(q))==SQLITE_ROW) {
        mark(report,sqlite3_column_int(q,0),sqlite3_column_int(q,0),REPORT_INCOMPLETE);
        rc=SQLITE_OK;
    }
    sqlite3_finalize(q);
    return rc==SQLITE_DONE ? SQLITE_OK : rc;
}

int report_snapshot(sqlite3 *db,sqlite3_int64 customer,sqlite3_int64 device,
                    sqlite3_int64 now,enum ReportPeriod mode,int offset,UsageReport *out)
{
    if ((customer<=0 && (customer!=REPORT_EVERYONE || device)) || device<0 || now<1577836800 || now>=4102444800LL ||
        (unsigned)mode>REPORT_YEAR || offset>0 || offset< -30000) return SQLITE_RANGE;
    *out=(UsageReport){0};
    sqlite3_int64 start=0,stop=0;
    int rc=bounds(db,now,mode,offset,&start,&stop);
    if (!rc) rc=daily(db,customer,device,now,start,stop,mode,out);
    if (!rc) rc=evidence(db,customer,device,now,out);
    if (rc) return rc;
    out->period.first=out->buckets[0].first;
    out->period.last=out->buckets[out->count-1].last;
    for (int i=0;i<out->count;i++) out->period.flags|=out->buckets[i].flags;
    return SQLITE_OK;
}

int usage_range(sqlite3 *db,sqlite3_int64 now,enum ReportPeriod mode,int offset,int *first,int *last)
{
    sqlite3_int64 start=0,stop=0;
    if (now<1577836800 || now>=4102444800LL || (unsigned)mode>REPORT_YEAR || offset>0 || offset< -30000)
        return SQLITE_RANGE;
    int rc=bounds(db,now,mode,offset,&start,&stop);
    if (rc) return rc;
    *first=date_key(start);
    *last=date_key(stop-DAY);
    return *first && *last ? SQLITE_OK : SQLITE_RANGE;
}

int usage_report(sqlite3 *db,sqlite3_int64 customer,sqlite3_int64 device,
                 sqlite3_int64 now,enum ReportPeriod mode,int offset,UsageReport *out)
{
    if (!db || !out || sqlite3_db_readonly(db,"main")!=1 || !sqlite3_get_autocommit(db))
        return SQLITE_MISUSE;
    UsageReport result;
    int rc=sqlite3_exec(db,"BEGIN",NULL,NULL,NULL);
    if (rc) return rc;
    rc=report_snapshot(db,customer,device,now,mode,offset,&result);
    if (!rc) rc=sqlite3_exec(db,"COMMIT",NULL,NULL,NULL);
    if (rc) {
        if (!sqlite3_get_autocommit(db)) sqlite3_exec(db,"ROLLBACK",NULL,NULL,NULL);
        return rc;
    }
    *out=result;
    return SQLITE_OK;
}
