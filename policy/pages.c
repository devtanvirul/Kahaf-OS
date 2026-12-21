#include "pages.h"
#include "report_internal.h"
#include <stddef.h>

/* Device zero sorts first. Subtract devices separately per direction and day
 * so opposite errors on different dates cannot cancel or overflow a sum. */
static int reconcile(sqlite3 *db,sqlite3_int64 customer,const UsageBucket *account)
{
    sqlite3_stmt *q=NULL;
    int rc=sqlite3_prepare_v2(db,
        "SELECT d.device,d.up,d.down,c.customer,s.device FROM usage_daily d "
        "LEFT JOIN usage_cursor c ON c.device=d.device "
        "LEFT JOIN usage_source s ON s.device=d.device "
        "WHERE d.day=?1 AND d.customer=?2 ORDER BY d.device",-1,&q,NULL);
    if (!rc) rc=sqlite3_bind_int64(q,2,customer);
    sqlite3_stmt *calendar=NULL;
    if (!rc) rc=sqlite3_prepare_v2(db,
        "SELECT strftime('%Y%m%d',printf('%04d-%02d-%02d',?1/10000,?1/100%100,?1%100),"
        "?2||' days')",-1,&calendar,NULL);
    if (!rc) rc=sqlite3_bind_int(calendar,1,account->first);
    for (int i=0;!rc && i<account->elapsed;i++) {
        rc=sqlite3_bind_int(calendar,2,i);
        if (rc) break;
        rc=sqlite3_step(calendar);
        if (rc!=SQLITE_ROW) break;
        int day=sqlite3_column_int(calendar,0);
        rc=sqlite3_reset(calendar);
        if (!rc) rc=sqlite3_bind_int(q,1,day);
        if (rc) break;
        sqlite3_int64 up=0,down=0;
        bool aggregate=false,device=false;
        while ((rc=sqlite3_step(q))==SQLITE_ROW) {
            sqlite3_int64 id=sqlite3_column_int64(q,0);
            sqlite3_int64 u=sqlite3_column_int64(q,1),d=sqlite3_column_int64(q,2);
            if (!id) {
                up=u;
                down=d;
                aggregate=true;
            } else {
                if (!aggregate || id<0 || u<0 || d<0 || u>up || d>down ||
                    sqlite3_column_int64(q,3)!=customer || sqlite3_column_int64(q,4)!=id) {
                    rc=SQLITE_MISMATCH;
                    break;
                }
                up-=u;
                down-=d;
                device=true;
            }
        }
        if (rc!=SQLITE_DONE) break;
        rc=(aggregate!=device || up || down) ? SQLITE_MISMATCH : sqlite3_reset(q);
    }
    sqlite3_finalize(calendar);
    sqlite3_finalize(q);
    return rc;
}

static int read_page(UsagePages *p,int limit,UsagePage *page)
{
    sqlite3_stmt *q=NULL;
    int rc=sqlite3_prepare_v2(p->db,
        "SELECT device FROM usage_cursor WHERE customer=? AND device>? "
        "ORDER BY device LIMIT ?",-1,&q,NULL);
    if (!rc) rc=sqlite3_bind_int64(q,1,p->customer);
    if (!rc) rc=sqlite3_bind_int64(q,2,p->after);
    if (!rc) rc=sqlite3_bind_int(q,3,limit+1);
    while (!rc) {
        rc=sqlite3_step(q);
        if (rc!=SQLITE_ROW) break;
        if (page->count==limit) {
            page->more=true;
            rc=SQLITE_DONE;
            break;
        }
        page->rows[page->count++].device=sqlite3_column_int64(q,0);
        rc=SQLITE_OK;
    }
    sqlite3_finalize(q);
    if (rc!=SQLITE_DONE) return rc;

    /* The roster query established the read snapshot. Compare versions only
     * on this connection. No transaction stays open between page requests. */
    rc=sqlite3_prepare_v2(p->db,"PRAGMA main.data_version",-1,&q,NULL);
    if (rc) return rc;
    rc=sqlite3_step(q);
    sqlite3_int64 version=rc==SQLITE_ROW ? sqlite3_column_int64(q,0) : 0;
    sqlite3_finalize(q);
    if (rc!=SQLITE_ROW) return rc;
    if (p->after && p->version!=version) return SQLITE_ABORT;
    p->version=version;

    UsageReport report;
    if (!p->after) {
        rc=report_snapshot(p->db,p->customer,0,p->now,p->mode,p->offset,&report);
        if (rc) return rc;
        rc=reconcile(p->db,p->customer,&report.period);
        if (rc) return rc;
        p->account=report.period;
    }
    page->account=p->account;
    for (int i=0;i<page->count;i++) {
        DeviceUsage *row=&page->rows[i];
        rc=report_snapshot(p->db,p->customer,row->device,p->now,p->mode,p->offset,&report);
        if (rc) return rc;
        row->period=report.period;
        p->after=row->device;
    }
    p->done=!page->more;
    return SQLITE_OK;
}

int usage_devices(sqlite3 *db,sqlite3_int64 customer,sqlite3_int64 now,
                  enum ReportPeriod mode,int offset,int limit,
                  UsagePages *pages,UsagePage *out)
{
    if (!db || !pages || !out || !sqlite3_get_autocommit(db) ||
        sqlite3_db_readonly(db,"main")!=1) return SQLITE_MISUSE;
    if (customer<=0 || limit<1 || limit>USAGE_PAGE_MAX) return SQLITE_RANGE;
    UsagePages p=*pages;
    if (p.db) {
        if (p.db!=db || p.customer!=customer || p.now!=now ||
            p.mode!=mode || p.offset!=offset) return SQLITE_MISUSE;
        if (p.done) return SQLITE_DONE;
    } else {
        p=(UsagePages){.db=db,.customer=customer,.now=now,.mode=mode,.offset=offset};
    }
    UsagePage page={0};
    int rc=sqlite3_exec(db,"BEGIN",NULL,NULL,NULL);
    if (rc) return rc;
    rc=read_page(&p,limit,&page);
    if (!rc) rc=sqlite3_exec(db,"COMMIT",NULL,NULL,NULL);
    if (rc) {
        if (!sqlite3_get_autocommit(db)) sqlite3_exec(db,"ROLLBACK",NULL,NULL,NULL);
        return rc;
    }
    *pages=p;
    *out=page;
    return SQLITE_OK;
}
