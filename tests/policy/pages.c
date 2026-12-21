#include "../../policy/pages.h"
#include "../../policy/scheduler.h"
#include <assert.h>
#include <stdio.h>

static const sqlite3_int64 now=1798740040; /* 2027-01-01 00:00:40 Dhaka */
static sqlite3 *db,*writer;

static void sql(const char *s)
{
    assert(!sqlite3_exec(writer,s,NULL,NULL,NULL));
}

static int page(UsagePages *p,UsagePage *out,int limit)
{
    return usage_devices(db,1,now,REPORT_WEEK,0,limit,p,out);
}

static void history(const char *path)
{
    assert(!sqlite3_open_v2(path,&db,SQLITE_OPEN_READONLY,NULL));
    UsagePages p={0};
    UsagePage out;
    assert(!page(&p,&out,1) && out.count==1 && out.more);
    assert(out.account.up==21 && out.account.down==32);
    assert(out.rows[0].device==11 && out.rows[0].period.total==33);
    assert(!(out.rows[0].period.flags&REPORT_INCOMPLETE));
    assert(!page(&p,&out,1) && out.count==1 && !out.more);
    assert(out.rows[0].device==12 && out.rows[0].period.total==20);
    assert(out.rows[0].period.flags&REPORT_INCOMPLETE);
    assert(out.account.flags&REPORT_INCOMPLETE);
    assert(page(&p,&out,1)==SQLITE_DONE);
    p=(UsagePages){0};
    assert(!usage_devices(db,2,now,REPORT_WEEK,0,16,&p,&out));
    assert(out.count==1 && !out.more && out.rows[0].device==21);
    assert(out.rows[0].period.total==122 && out.account.total==122);
    assert(!sqlite3_close(db));
    puts("PASS retained history, scoped incomplete flag, MAC transfer and replacement");
}

static void populate(void)
{
    sql("BEGIN");
    for (int i=1;i<=32;i++) {
        /* Sparse IDs including one above the exact JS integer range. */
        sqlite3_int64 id=i==32 ? 9007199254740993LL : i*11;
        char *s=sqlite3_mprintf(
            "INSERT INTO usage_cursor VALUES(%lld,1,20270101,1,2,%d,%d);"
            "INSERT INTO usage_source VALUES(%lld,2,1798740010);"
            "INSERT INTO usage_daily VALUES(20261231,1,%lld,%d,%d);"
            "INSERT INTO usage_daily VALUES(20270101,1,%lld,%d,%d);",
            id,4*i,6*i,id,id,i,2*i,id,3*i,4*i);
        assert(s);
        sql(s);
        sqlite3_free(s);
    }
    sql("INSERT INTO usage_daily VALUES(20261231,1,0,528,1056),(20270101,1,0,1584,2112);"
        "INSERT INTO usage_cursor VALUES(15,2,20270101,1,1,0,0);"
        "INSERT INTO usage_source VALUES(15,2,1798740010);"
        "INSERT INTO usage_daily VALUES(20270101,2,0,0,0),(20270101,2,15,0,0);"
        "COMMIT");
}

static void walk(int limit,enum ReportPeriod mode,int offset)
{
    UsagePages pages={0};
    UsagePage out;
    int n=0;
    uint64_t up=0,down=0;
    do {
        assert(!usage_devices(db,1,now,mode,offset,limit,&pages,&out));
        assert(sqlite3_get_autocommit(db));
        assert(out.count>0 && out.count<=limit);
        for (int i=0;i<out.count;i++) {
            DeviceUsage *row=&out.rows[i];
            n++;
            assert(row->device==(n==32 ? 9007199254740993LL : n*11));
            assert(row->period.up+row->period.down==row->period.total);
            up+=row->period.up;
            down+=row->period.down;
        }
        assert(out.more==(n<32));
    } while (out.more);
    assert(n==32 && up==out.account.up && down==out.account.down);
    assert(up+down==out.account.total);
    assert(usage_devices(db,1,now,mode,offset,limit,&pages,&out)==SQLITE_DONE);
}

static void mismatch(const char *mutation)
{
    UsagePages pages={0};
    UsagePage out={.count=99};
    sql("BEGIN");
    sql(mutation);
    sql("COMMIT");
    assert(page(&pages,&out,2)==SQLITE_MISMATCH);
    assert(!pages.db && out.count==99 && sqlite3_get_autocommit(db));
}

int main(int argc,char **argv)
{
    assert(argc==3);
    history(argv[1]);
    assert(!sqlite3_open(argv[2],&writer) && !schedule_init(writer));
    assert(!sqlite3_open_v2(argv[2],&db,SQLITE_OPEN_READONLY,NULL));
    populate();
    UsagePages pages={0};
    UsagePage out={0};
    assert(usage_devices(writer,1,now,REPORT_WEEK,0,1,&pages,&out)==SQLITE_MISUSE);
    assert(page(&pages,&out,0)==SQLITE_RANGE && page(&pages,&out,17)==SQLITE_RANGE);
    assert(!usage_devices(db,3,now,REPORT_DAY,0,3,&pages,&out));
    assert(!out.count && !out.more && out.account.flags&REPORT_UNRECORDED);
    pages=(UsagePages){0};
    assert(!usage_devices(db,2,now,REPORT_DAY,0,3,&pages,&out));
    assert(out.count==1 && out.rows[0].period.recorded==1 && !out.account.total);

    for (int mode=REPORT_DAY;mode<=REPORT_YEAR;mode++) {
        walk(1,mode,0);
        walk(7,mode,-1);
        walk(16,mode,0);
    }
    pages=(UsagePages){0};
    assert(!page(&pages,&out,2));
    assert(usage_devices(db,2,now,REPORT_WEEK,0,2,&pages,&out)==SQLITE_MISUSE);
    assert(usage_devices(db,1,now+1,REPORT_WEEK,0,2,&pages,&out)==SQLITE_MISUSE);
    assert(usage_devices(db,1,now,REPORT_YEAR,0,2,&pages,&out)==SQLITE_MISUSE);
    assert(usage_devices(db,1,now,REPORT_WEEK,-1,2,&pages,&out)==SQLITE_MISUSE);
    /* A valid write must succeed between reads and invalidate the old walk. */
    sql("UPDATE usage_daily SET up=up+1 WHERE day=20270101 AND customer=1 AND device IN (0,33)");
    assert(page(&pages,&out,2)==SQLITE_ABORT);
    assert(pages.after==22 && out.rows[0].device==11 && out.account.up==2112);
    walk(5,REPORT_WEEK,0);
    puts("PASS bounded keyset pages, 64-bit IDs, empty and zero, scope and concurrent write restart");

    /* These changes preserve the weekly grand total but corrupt the breakdown. */
    mismatch("UPDATE usage_daily SET up=up+1,down=down-1 WHERE customer=1 AND device=0");
    sql("UPDATE usage_daily SET up=up-1,down=down+1 WHERE customer=1 AND device=0");
    mismatch("UPDATE usage_daily SET up=up+CASE day WHEN 20261231 THEN 1 ELSE -1 END "
             "WHERE customer=1 AND device=0");
    sql("UPDATE usage_daily SET up=up+CASE day WHEN 20261231 THEN -1 ELSE 1 END "
        "WHERE customer=1 AND device=0");
    mismatch("INSERT INTO usage_daily VALUES(20270101,1,15,0,0)");
    sql("DELETE FROM usage_daily WHERE customer=1 AND device=15");
    mismatch("INSERT INTO usage_daily VALUES(20261230,1,0,0,0)");
    sql("DELETE FROM usage_daily WHERE day=20261230");
    mismatch("INSERT INTO usage_daily VALUES(20261230,1,11,0,0)");
    assert(!sqlite3_close(db) && !sqlite3_close(writer));
    printf("PASS per-day and directional reconciliation, orphan and zero-row rejection. Page %zu bytes\n",sizeof out);
}
