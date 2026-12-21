#include "../../policy/scheduler.h"
#include "../../policy/pages.h"
#include "../../backend/registry.h"
#include <assert.h>
#include <stdio.h>
#include <inttypes.h>
#include <unistd.h>
#include <sys/wait.h>

static const sqlite3_int64 midnight=1798740000; /* 2026-12-31 18:00 UTC */
static const char *one="02ABCD000001", *two="02ABCD000002", *three="02ABCD000003";

static void change(sqlite3 *db,enum Change op,int owner,int version,int device,const char *mac)
{
    ChangeSet c={op,owner,version,version+1,device,20261231,"Lab","01700",mac,3,
                 {20261231,31,5,500,0,false,false}};
    assert(!registry_change(db,&c));
}

static sqlite3 *ledger(const char *path)
{
    sqlite3 *db=NULL;
    assert(!sqlite3_open(path,&db) && !rollup_init(db));
    return db;
}

static sqlite3 *reader(const char *path)
{
    sqlite3 *db=NULL;
    assert(!sqlite3_open_v2(path,&db,SQLITE_OPEN_READONLY,NULL));
    return db;
}

static void totals(sqlite3 *db,int day,int owner,int device,int up,int down)
{
    sqlite3_stmt *s=NULL;
    assert(!sqlite3_prepare_v2(db,"SELECT up,down FROM usage_daily "
        "WHERE day=? AND customer=? AND device=?",-1,&s,NULL));
    assert(!sqlite3_bind_int(s,1,day) && !sqlite3_bind_int(s,2,owner));
    assert(!sqlite3_bind_int(s,3,device));
    assert(sqlite3_step(s)==SQLITE_ROW);
    assert(sqlite3_column_int64(s,0)==up && sqlite3_column_int64(s,1)==down);
    assert(!sqlite3_finalize(s));
}

static int reject(void *unused)
{
    (void)unused;
    return 1;
}

static int guest_sample(void *ctx,sqlite3_int64 requested,Snapshot *out)
{
    Snapshot *sample=ctx;
    assert(requested==sample->stamp);
    *out=*sample;
    return SQLITE_OK;
}

/* Use the same registry that supplied the guest decisions. Station 3 maps
 * to device 2 and station 6 to device 5. Never use a guest label as owner. */
static void measured(const char *source,const char *path)
{
    sqlite3 *r=reader(source),*db=ledger(path);
    Snapshot sample={midnight-1,2,{{2,2,"020000000003",1,1,0,0},{5,2,"020000000006",1,1,0,0}}};
    Counter *rows=sample.rows;
    assert(!schedule_init(db));
    assert(!usage_tick(db,r,midnight-1,false,guest_sample,&sample));
    for (int i=0;i<2;i++) {
        int label;
        assert(scanf("%d %" SCNu64 " %" SCNu64,&label,&rows[i].up,&rows[i].down)==3);
        assert(label==(i ? 5 : 2));
        rows[i].sequence++;
    }
    char extra;
    assert(scanf(" %c",&extra)==EOF);
    sample.stamp=midnight;
    assert(!usage_tick(db,r,midnight,false,guest_sample,&sample));
    assert(!sqlite3_close(db));
    db=ledger(path);
    assert(!schedule_init(db));
    assert(!usage_tick(db,r,midnight,true,guest_sample,&sample));
    puts("PASS scheduled guest midnight delivery");
    totals(db,20261231,2,0,276,476);
    totals(db,20261231,5,0,676,876);
    totals(db,20261231,2,2,276,476);
    totals(db,20261231,5,5,676,876);
    assert(!sqlite3_close(db) && !sqlite3_close(r));
    sqlite3 *view=reader(path);
    UsageReport report;
    for (int period=REPORT_DAY;period<=REPORT_YEAR;period++) {
        assert(!usage_report(view,2,0,midnight-1,period,0,&report));
        assert(report.period.up==276 && report.period.down==476);
        assert(!usage_report(view,5,5,midnight-1,period,0,&report));
        assert(report.period.up==676 && report.period.down==876);
        for (int id=2;id<=5;id+=3) {
            UsagePages pages={0};
            UsagePage page;
            assert(!usage_devices(view,id,midnight-1,period,0,1,&pages,&page));
            assert(page.count==1 && !page.more && page.rows[0].device==id);
            assert(page.rows[0].period.up==page.account.up && page.account.up==(id==2?276:676));
            assert(page.rows[0].period.down==page.account.down && page.account.down==(id==2?476:876));
        }
    }
    assert(!sqlite3_close(view));
    puts("PASS measured guest device pages reconcile in all four periods");
    puts("PASS measured OpenWrt interval in all four usage reports");
    puts("PASS guest intervals mapped through the read-only registry and replayed");
}

int main(int argc,char **argv)
{
    if (argc==4) {
        measured(argv[1],argv[2]);
        return 0;
    }
    assert(argc==3);
    sqlite3 *writer=NULL;
    assert(!store_open(argv[1],true,&writer) && !registry_upgrade(writer));
    change(writer,ENROLL,1,0,0,NULL);
    change(writer,ENROLL,2,0,0,NULL);
    change(writer,ATTACH,1,1,11,one);
    change(writer,ATTACH,1,2,12,two);
    assert(!sqlite3_close(writer));
    Counter rows[]={{11,2,one,1,1,0,0},{12,3,two,1,1,0,0}};
    pid_t pid=fork();
    assert(pid>=0);
    if (!pid) {
        sqlite3 *r=reader(argv[1]),*db=ledger(argv[2]);
        assert(!collect_usage(db,r,midnight-5,rows,2));
        rows[0]=(Counter){11,2,one,1,2,10,20};
        assert(!collect_usage(db,r,midnight-4,rows,1));
        _exit(0); /* Committed, no clean shutdown. */
    }
    int status;
    assert(waitpid(pid,&status,0)==pid && WIFEXITED(status) && !WEXITSTATUS(status));
    sqlite3 *r=reader(argv[1]),*db=ledger(argv[2]);
    assert(!store_open(argv[1],false,&writer));
    rows[0]=(Counter){11,2,one,1,2,10,20};
    assert(collect_usage(db,writer,midnight-4,rows,1)==SQLITE_MISUSE);
    assert(!collect_usage(db,r,midnight-4,rows,1));
    assert(collect_usage(db,r,midnight-3,rows,1));
    rows[0].sequence++;
    assert(collect_usage(db,r,midnight-5,rows,1));
    assert(collect_usage(db,r,midnight-4,rows,1));
    rows[0].up=9;
    assert(collect_usage(db,r,midnight-3,rows,1));
    rows[0].up=15;
    change(writer,EDIT,1,3,0,NULL);
    assert(!collect_usage(db,r,midnight-3,rows,1));
    change(writer,REPLACE_MAC,1,4,11,three);
    change(writer,ATTACH,2,1,21,one);
    rows[0].sequence++;
    assert(collect_usage(db,r,midnight-2,rows,1));
    rows[0]=(Counter){11,5,three,1,4,20,30};
    assert(collect_usage(db,r,midnight-2,rows,1));
    rows[0]=(Counter){11,5,three,3,1,0,0};
    assert(collect_usage(db,r,midnight-2,rows,1));
    rows[0]=(Counter){11,5,three,2,1,1,0};
    assert(collect_usage(db,r,midnight-2,rows,1));
    rows[0].up=0;
    rows[1].binding=4;
    assert(collect_usage(db,r,midnight-2,rows,2));
    rows[1]=(Counter){12,3,two,1,2,3,6};
    sqlite3_commit_hook(db,reject,NULL);
    assert(collect_usage(db,r,midnight-2,rows,2));
    sqlite3_commit_hook(db,NULL,NULL);
    totals(db,20261231,1,0,15,20);
    assert(!collect_usage(db,r,midnight-2,rows,2));
    Counter next={21,2,one,1,1,0,0};
    assert(!collect_usage(db,r,midnight-2,&next,1));
    rows[0]=(Counter){11,5,three,2,2,5,10};
    rows[1]=(Counter){12,3,two,1,3,8,8};
    next=(Counter){21,2,one,1,2,101,202};
    assert(collect_usage(db,r,midnight+1,rows,2));
    assert(!collect_usage(db,r,midnight,rows,2));
    assert(!collect_usage(db,r,midnight,&next,1));
    assert(!sqlite3_close(db));
    db=ledger(argv[2]);
    assert(!collect_usage(db,r,midnight,rows,2));
    totals(db,20261231,1,11,20,30);
    totals(db,20261231,1,0,28,38);
    totals(db,20261231,2,0,101,202);
    rows[0]=(Counter){11,5,three,2,3,7,17};
    rows[1]=(Counter){12,3,two,1,4,10,11};
    assert(!collect_usage(db,r,midnight+1,rows,2));
    totals(db,20270101,1,0,4,10);
    rows[0]=(Counter){11,5,three,3,1,0,0};
    assert(!collect_usage(db,r,midnight+2,rows,1));
    rows[0]=(Counter){11,5,three,2,4,10,20};
    assert(collect_usage(db,r,midnight+3,rows,1));
    rows[0]=(Counter){11,5,three,3,2,1,2};
    assert(!collect_usage(db,r,midnight+3,rows,1));
    totals(db,20270101,1,0,5,12);
    change(writer,REPLACE_MAC,1,5,11,"02ABCD000004");
    change(writer,REPLACE_MAC,1,6,11,three);
    rows[0].sequence++;
    assert(collect_usage(db,r,midnight+4,rows,1)); /* MAC returned, stale binding */
    rows[0]=(Counter){11,7,three,4,1,0,0};
    assert(!collect_usage(db,r,midnight+4,rows,1));
    change(writer,DETACH,1,7,11,NULL);
    rows[0].sequence++;
    assert(collect_usage(db,r,midnight+5,rows,1));
    change(writer,RETIRE,2,2,0,NULL);
    next.sequence++;
    assert(collect_usage(db,r,midnight+4,&next,1));
    totals(db,20261231,2,0,101,202);
    assert(!sqlite3_close(writer) && !sqlite3_close(r) && !sqlite3_close(db));
    puts("PASS registry ownership, replacement, restart, reset, atomic rollback and Dhaka midnight");
}
