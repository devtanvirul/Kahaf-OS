#include "../../policy/report.h"
#include "../../policy/scheduler.h"
#include <assert.h>
#include <stdio.h>
#include <inttypes.h>
#include <limits.h>

static const sqlite3_int64 midnight=1798740000; /* Dhaka 2027-01-01 */
static sqlite3 *reader;
static UsageReport get(int owner,int device,sqlite3_int64 now,enum ReportPeriod mode,int delta)
{
    UsageReport r;
    assert(usage_report(reader,owner,device,now,mode,delta,&r)==SQLITE_OK);
    assert(r.count>0 && r.count<=31);
    return r;
}

static void retirement(const char *path)
{
    assert(!sqlite3_open_v2(path,&reader,SQLITE_OPEN_READONLY,NULL));
    UsageReport r=get(1,0,midnight+40,REPORT_WEEK,0);
    assert(r.period.first==20261228 && r.period.last==20270103 && r.count==7);
    assert(r.period.up==21 && r.period.down==32 && r.period.total==53);
    assert(r.period.elapsed==5 && r.period.recorded==2);
    assert(r.buckets[3].total==49 && !r.buckets[3].flags);
    assert(r.buckets[4].total==4 && (r.buckets[4].flags&REPORT_INCOMPLETE));
    assert(!r.buckets[5].elapsed && !r.buckets[5].flags);
    assert(get(1,11,midnight+40,REPORT_DAY,-1).period.total==33);
    assert(get(1,12,midnight+40,REPORT_DAY,-1).period.total==16);
    assert(get(2,21,midnight+40,REPORT_DAY,-1).period.total==90);
    assert(get(1,21,midnight+40,REPORT_DAY,-1).period.flags==REPORT_UNRECORDED);
    r=get(2,0,midnight+40,REPORT_DAY,0);
    assert(r.period.up==17 && r.period.down==15 && r.period.flags==REPORT_IN_PROGRESS);
    assert(!(get(1,0,midnight+40,REPORT_YEAR,-1).period.flags&REPORT_INCOMPLETE));
    /* Everyone is the exact sum of the accounts, in every interval. */
    const enum ReportPeriod modes[]={REPORT_DAY,REPORT_WEEK,REPORT_MONTH,REPORT_YEAR};
    for (int m=0;m<4;m++) for (int back=-1;back<=0;back++) {
        UsageReport all=get(REPORT_EVERYONE,0,midnight+40,modes[m],back);
        UsageReport one=get(1,0,midnight+40,modes[m],back),two=get(2,0,midnight+40,modes[m],back);
        assert(all.count==one.count && all.period.first==one.period.first && all.period.last==one.period.last);
        assert(all.period.up==one.period.up+two.period.up && all.period.down==one.period.down+two.period.down);
        assert(all.period.recorded<=one.period.recorded+two.period.recorded);
        for (int i=0;i<all.count;i++) {
            assert(all.buckets[i].total==one.buckets[i].total+two.buckets[i].total);
            assert(!(all.buckets[i].recorded)==!(one.buckets[i].recorded+two.buckets[i].recorded));
            unsigned kept=REPORT_INCOMPLETE|REPORT_PENDING|REPORT_OVERDUE;
            assert((all.buckets[i].flags&kept)==((one.buckets[i].flags|two.buckets[i].flags)&kept));
        }
        int first,last;
        assert(!usage_range(reader,midnight+40,modes[m],back,&first,&last));
        assert(first==all.period.first && last==all.period.last);
    }
    assert(!sqlite3_close(reader));
    puts("PASS read-only account and device totals after transfer, retirement and incomplete closure");
}

static void sql(sqlite3 *w,const char *s)
{
    assert(!sqlite3_exec(w,s,NULL,NULL,NULL));
}

int main(int argc,char **argv)
{
    assert(argc==3);
    retirement(argv[1]);
    sqlite3 *w=NULL;
    assert(!sqlite3_open(argv[2],&w) && !schedule_init(w));
    assert(!sqlite3_open_v2(argv[2],&reader,SQLITE_OPEN_READONLY,NULL));
    UsageReport out={.count=99};
    assert(usage_report(w,1,0,midnight,REPORT_DAY,0,&out)==SQLITE_MISUSE);
    assert(usage_report(reader,0,0,midnight,REPORT_DAY,0,&out)==SQLITE_RANGE);
    assert(usage_report(reader,REPORT_EVERYONE,1,midnight,REPORT_DAY,0,&out)==SQLITE_RANGE);
    assert(usage_report(reader,-2,0,midnight,REPORT_DAY,0,&out)==SQLITE_RANGE);
    assert(usage_report(reader,1,-1,midnight,REPORT_DAY,0,&out)==SQLITE_RANGE);
    assert(usage_report(reader,1,0,midnight,REPORT_DAY,1,&out)==SQLITE_RANGE);
    assert(usage_report(reader,1,0,midnight,REPORT_YEAR,INT_MIN,&out)==SQLITE_RANGE);
    assert(usage_report(reader,1,0,midnight,4,0,&out)==SQLITE_RANGE);
    assert(out.count==99);
    sql(w,"INSERT INTO usage_daily VALUES(20261231,7,0,0,0),(20261231,7,71,0,0);"
          "INSERT INTO usage_cursor VALUES(71,7,20261231,1,1,0,0);"
          "INSERT INTO usage_source VALUES(71,1,1798739990);");
    UsageReport r=get(7,0,midnight+1,REPORT_DAY,-1);
    assert(r.period.recorded==1 && !r.period.total && r.period.flags==REPORT_OVERDUE);
    assert(get(7,71,midnight+1,REPORT_DAY,-1).period.flags==REPORT_OVERDUE);
    assert(get(8,0,midnight+1,REPORT_DAY,-1).period.flags==REPORT_UNRECORDED);
    sql(w,"INSERT INTO usage_pending VALUES(71,1,'02AB00000001',1,2,77,88,1798740000,1)");
    r=get(7,0,midnight+1,REPORT_DAY,-1);
    assert(!r.period.total && r.period.flags==REPORT_PENDING);
    assert(!sqlite3_db_readonly(w,"main") && sqlite3_db_readonly(reader,"main")==1);
    sql(w,"DELETE FROM usage_pending; UPDATE usage_source SET stamp=1798740000;"
          "INSERT INTO usage_daily VALUES(20270102,7,0,11,22);");
    assert(!get(7,0,midnight+1,REPORT_DAY,-1).period.flags);
    assert(!get(7,0,midnight+1,REPORT_MONTH,0).period.total);
    sql(w,"INSERT INTO usage_daily VALUES(20261201,8,0,9223372036854775807,9223372036854775807),"
          "(20261202,8,0,2,0)");
    assert(usage_report(reader,8,0,midnight,REPORT_MONTH,-1,&out)==SQLITE_TOOBIG);
    assert(out.count==99 && sqlite3_get_autocommit(reader));
    sql(w,"DELETE FROM usage_daily WHERE customer=8");
    sql(w,"WITH RECURSIVE dates(d) AS (VALUES('2024-01-01') UNION ALL "
          "SELECT date(d,'+1 day') FROM dates WHERE d<'2024-12-31') "
          "INSERT INTO usage_daily SELECT CAST(strftime('%Y%m%d',d) AS INTEGER),"
          "9,0,1,2 FROM dates");
    r=get(9,0,midnight,REPORT_YEAR,-3);
    assert(r.count==12 && r.period.recorded==366 && r.period.elapsed==366);
    assert(r.period.up==366 && r.period.down==732 && r.period.total==1098);
    assert(!r.period.flags && r.buckets[1].total==87 && r.buckets[1].last==20240229);
    assert(r.buckets[11].recorded==31 && r.buckets[11].total==93);
    puts("PASS leap-year aggregation across 366 recorded days");
    puts("PASS report isolation, zero vs absent, pending, overdue, future exclusion and overflow");
    printf("REPORT_BYTES %zu\n",sizeof out);
    /* Independent v7.3 span cases from the Node harness. */
    int64_t now;
    int mode,offset,start,end,cases=0;
    while (scanf("%" SCNd64 " %d %d %d %d",&now,&mode,&offset,&start,&end)==5) {
        r=get(7,0,now,mode,offset);
        assert(r.period.first==start && r.period.last==end);
        cases++;
    }
    assert(feof(stdin) && cases>=100);
    printf("PASS %d v7.3 calendar comparisons\n",cases);
    assert(!sqlite3_close(reader) && !sqlite3_close(w));
}
