#define _POSIX_C_SOURCE 200809L
/* The real recorder and stores with a simulated clock and counter table. */
#include "../../traffic/recorder.h"
#include "../../policy/report.h"
#include "../../policy/usage_store.h"
#include "../../backend/registry.h"
#include <assert.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

enum { NEW_YEAR=1798740000 }; /* 2027-01-01 00:00 in Dhaka */
static Recorder r;
static int64_t wall=NEW_YEAR-2000,boot=5000;
static bool synced;
static int lag; /* seconds that one counter read takes */
static enum MeterResult fault;
static struct { Station s; uint64_t up,down; } table[METER_MAX];
static size_t rows;
static bool installed;
static int resets;

static enum MeterResult set(void *ctx,bool reset,const Station *want,size_t count)
{
    (void)ctx;
    static struct { Station s; uint64_t up,down; } old[METER_MAX];
    size_t had=reset ? 0 : rows;
    if (reset) resets++;
    if (count && fault) return fault;
    if (!reset && !installed) return METER_LOST;
    memcpy(old,table,sizeof old);
    memset(table,0,sizeof table);
    for (size_t i=0;i<count;i++) {
        table[i].s=want[i];
        for (size_t k=0;k<had;k++) if (!memcmp(&old[k].s,&want[i],sizeof *want)) {
            table[i].up=old[k].up;
            table[i].down=old[k].down;
        }
    }
    rows=count;
    installed=count>0;
    return METER_OK;
}

static enum MeterResult take(void *ctx,Reading *out,size_t *count)
{
    (void)ctx;
    if (fault) return fault;
    if (!installed) return METER_LOST;
    for (size_t i=0;i<rows;i++) out[i]=(Reading){table[i].s.key,table[i].up,table[i].down};
    *count=rows;
    wall+=lag;
    return METER_OK;
}

static bool clocks(void *ctx,int64_t *w,int64_t *b,bool *s)
{
    (void)ctx;
    *w=wall;
    *b=boot;
    *s=synced;
    return true;
}

static void traffic(unsigned char last,uint64_t up,uint64_t down)
{
    for (size_t i=0;i<rows;i++) if (table[i].s.mac[5]==last) {
        table[i].up+=up;
        table[i].down+=down;
        return;
    }
    assert(!"counter missing");
}

/* One step per second, as the real loop does around a deadline. */
static void advance(int seconds)
{
    while (seconds--) {
        wall++;
        boot++;
        recorder_step(&r);
    }
}

static void edit(enum Change op,int owner,int version,int device,const char *mac)
{
    sqlite3 *w=NULL;
    assert(!store_open("billing.db",access("billing.db",F_OK)!=0,&w) && !registry_upgrade(w));
    ChangeSet c={op,owner,version,version+1,device,20261201,"Lab","01700",mac,METER_MAX+50,
                 {20261231,31,5,500,0,false,false}};
    assert(!registry_change(w,&c));
    assert(!sqlite3_close(w));
}

static sqlite3_int64 scalar_of(const char *file,const char *sql)
{
    sqlite3 *db=NULL;
    sqlite3_stmt *q=NULL;
    assert(!sqlite3_open_v2(file,&db,SQLITE_OPEN_READONLY,NULL));
    assert(!sqlite3_prepare_v2(db,sql,-1,&q,NULL) && sqlite3_step(q)==SQLITE_ROW);
    sqlite3_int64 n=sqlite3_column_int64(q,0);
    assert(!sqlite3_finalize(q) && !sqlite3_close(db));
    return n;
}

static sqlite3_int64 scalar(const char *sql) { return scalar_of("usage.db",sql); }
static sqlite3_int64 hourly(const char *sql) { return scalar_of("hours.db",sql); }

static UsageReport day(int owner,int device,int offset)
{
    sqlite3 *db=NULL;
    UsageReport report;
    assert(!sqlite3_open_v2("usage.db",&db,SQLITE_OPEN_READONLY,NULL));
    assert(!usage_report(db,owner,device,wall,REPORT_DAY,offset,&report) && !sqlite3_close(db));
    return report;
}

/* SQLite counts committed write transactions in the file header. */
static unsigned writes_of(const char *file)
{
    unsigned char b[4];
    int fd=open(file,O_RDONLY);
    assert(fd>=0 && pread(fd,b,4,24)==4 && !close(fd));
    return (unsigned)b[0]<<24|(unsigned)b[1]<<16|(unsigned)b[2]<<8|b[3];
}

static unsigned writes(void) { return writes_of("usage.db"); }

static void copy(const char *from,const char *to)
{
    char buf[4096];
    int in=open(from,O_RDONLY),out=open("swap",O_CREAT|O_EXCL|O_WRONLY,0600);
    ssize_t n;
    assert(in>=0 && out>=0);
    while ((n=read(in,buf,sizeof buf))>0) assert(write(out,buf,(size_t)n)==n);
    assert(!close(in) && !close(out) && !rename("swap",to));
}

static void start(void)
{
    memset(&r,0,sizeof r);
    r.probe=(Probe){NULL,set,take,clocks};
}

int main(int argc,char **argv)
{
    assert(argc==2 && !chdir(argv[1]));
    umask(0077);
    start();
    edit(ENROLL,1,0,0,NULL);
    edit(ENROLL,2,0,0,NULL);

    /* No store and no table before the clock is trusted. */
    advance(5);
    assert(r.state.mode==TRAFFIC_CLOCK && access("usage.db",F_OK) && !installed);
    synced=true;
    wall-=40000000; /* synchronized, but before 2026 */
    advance(3);
    assert(r.state.mode==TRAFFIC_CLOCK && access("usage.db",F_OK));
    wall+=40000000;
    advance(3);
    assert(r.state.mode==TRAFFIC_EMPTY && !scalar("SELECT count(*) FROM usage_daily"));
    puts("PASS no recording before a synchronized 2026 clock");

    edit(ATTACH,1,1,11,"02ABCD000001");
    edit(ATTACH,2,1,21,"02ABCD000002");
    advance(2);
    assert(r.state.mode==TRAFFIC_RECORDING && r.state.recording==2 && rows==2);
    unsigned base=writes();
    traffic(1,100,1000);
    traffic(2,7,70);
    edit(EDIT,1,2,0,NULL); /* A profile or payment write is not a device change. */
    advance(297);
    assert(writes()==base && !day(1,0,0).period.total);
    advance(3);
    assert(writes()==base+1);
    assert(day(1,0,0).period.up==100 && day(1,11,0).period.down==1000);
    assert(day(2,21,0).period.up==7 && day(2,0,0).period.down==70);
    assert(day(1,0,0).period.flags==(REPORT_IN_PROGRESS|REPORT_INCOMPLETE));
    advance(600);
    assert(writes()==base+3);
    puts("PASS one stored batch per five minutes, separate customers, first day marked partial");

    /* Exact midnight, read within one second. */
    advance((int)(NEW_YEAR-1-wall));
    traffic(1,1,2);
    advance(1);
    assert(wall==NEW_YEAR && r.last==NEW_YEAR);
    traffic(1,10,20);
    advance(301);
    assert(day(1,0,-1).period.up==101 && day(1,0,0).period.up==10 && day(1,0,0).period.down==20);
    assert(!(day(1,0,0).period.flags&REPORT_INCOMPLETE));
    puts("PASS midnight reading splits the days at the exact second");

    /* A slow read across the next midnight cannot be used for either day. */
    advance((int)(NEW_YEAR+86400-1-wall));
    lag=3;
    advance(1);
    lag=0;
    advance(2);
    assert(r.state.mode==TRAFFIC_RECORDING);
    assert((day(1,0,-1).period.flags&REPORT_INCOMPLETE) && (day(1,0,0).period.flags&REPORT_INCOMPLETE));
    /* Suspend past two midnights: the missing day has no row and no zero. */
    traffic(1,500,500);
    advance(300);
    wall+=2*86400;
    boot+=2*86400;
    advance(2);
    UsageReport gone=day(1,0,-1);
    assert(!gone.period.recorded && (gone.period.flags&REPORT_UNRECORDED));
    assert(day(1,0,-2).period.up==500 && (day(1,0,-2).period.flags&REPORT_INCOMPLETE));
    assert(day(1,0,0).period.flags&REPORT_INCOMPLETE);
    puts("PASS missed midnights leave a visible gap and no invented day");

    /* Counter regression and a lost table start again without double counting. */
    advance(301);
    traffic(1,40,40);
    advance(300);
    for (size_t i=0;i<rows;i++) table[i].up=table[i].down=0;
    traffic(1,5,5);
    advance(300);
    traffic(1,6,6);
    advance(301);
    assert(day(1,0,0).period.up==46);
    installed=false;
    base=writes();
    advance(65);
    assert(r.state.mode==TRAFFIC_RECORDING && installed && writes()==base+1);
    for (int i=0;i<10;i++) { installed=false; advance(60); }
    assert(writes()<=base+4); /* Repeated removal cannot wear the flash. */
    advance(301);
    traffic(1,4,4);
    advance(301);
    assert(day(1,0,0).period.up==50);
    puts("PASS counter regression, lost table and bounded rewrites");

    /* A held lock delays the batch. The reading and its time stay the same. */
    sqlite3 *other=NULL;
    assert(!sqlite3_open("usage.db",&other) && !sqlite3_exec(other,"BEGIN IMMEDIATE",NULL,NULL,NULL));
    traffic(1,3,3);
    int64_t before=r.last;
    while (!r.held) advance(1);
    int64_t stamp=r.batch.stamp;
    assert(r.last==before);
    traffic(1,8,8);
    assert(!sqlite3_exec(other,"ROLLBACK",NULL,NULL,NULL) && !sqlite3_close(other));
    advance(6);
    assert(!r.held && r.last==stamp && day(1,0,0).period.up==53);
    advance(301);
    assert(day(1,0,0).period.up==61);
    puts("PASS busy store keeps the reading and retries it");

    /* Replace, transfer and detach while counting. */
    edit(REPLACE_MAC,1,3,11,"02ABCD000003");
    edit(ATTACH,2,2,22,"02ABCD000001");
    advance(35);
    assert(rows==3);
    traffic(3,1,1);
    traffic(1,1000,1000); /* The old MAC now belongs to customer 2. */
    advance(301);
    assert(day(1,0,0).period.up==62 && day(2,22,0).period.up==1000);
    assert(day(1,11,0).period.flags&REPORT_INCOMPLETE);
    edit(DETACH,2,3,22,NULL);
    advance(35);
    assert(rows==2 && scalar("SELECT state FROM usage_retired WHERE device=22")==USAGE_INCOMPLETE);
    assert(day(2,22,0).period.up==1000 && !r.state.mismatched);
    puts("PASS replacement, transfer and detach never move bytes between customers");

    /* Small backward steps wait, a larger one stops recording. */
    advance(5);
    wall-=2000;
    advance(3);
    assert(r.state.mode==TRAFFIC_CLOCK && !rows);
    advance(2000);
    assert(r.state.mode==TRAFFIC_RECORDING);
    synced=false;
    advance(301);
    assert(r.state.mode==TRAFFIC_RECORDING); /* Lost time server, steady clock. */
    wall+=1000;
    advance(1);
    assert(r.state.mode==TRAFFIC_CLOCK); /* A jump needs a new synchronization. */
    synced=true;
    advance(301);
    assert(r.state.mode==TRAFFIC_RECORDING);
    fault=METER_OFFLOAD;
    advance(65);
    assert(r.state.mode==TRAFFIC_OFFLOAD && !rows);
    fault=METER_OK;
    advance(301);
    assert(r.state.mode==TRAFFIC_RECORDING);
    puts("PASS backward clock, unsynchronized jump and flow offload stop recording");

    /* A billing restore replaces the file under the running recorder. */
    copy("billing.db","later.db");
    edit(ATTACH,1,4,23,"02ABCD000009");
    advance(35);
    traffic(9,900,900);
    advance(301);
    assert(day(1,23,0).period.up==900);
    copy("billing.db","newest.db");
    copy("later.db","billing.db");
    advance(35);
    assert(r.state.mismatched==1 && r.state.recording==2 && rows==2);
    /* The restored registry gives number 23 to another customer. */
    edit(ATTACH,2,4,23,"02ABCD000009");
    advance(35);
    assert(r.state.mismatched==1 && rows==2);
    traffic(3,2,2);
    advance(301);
    assert(day(1,23,0).period.up==900 && !day(2,23,0).period.recorded);
    assert(scalar("SELECT customer FROM usage_cursor WHERE device=23")==1);
    copy("newest.db","billing.db");
    advance(35);
    assert(!r.state.mismatched && rows==3);
    traffic(9,1,1);
    advance(301);
    assert(day(1,23,0).period.up==901 && (day(1,23,0).period.flags&REPORT_INCOMPLETE));
    puts("PASS billing restore keeps history, refuses a reused number and can resume");

    /* A clean stop stores the last minutes. A restart begins a new epoch. */
    traffic(9,5,5);
    advance(10);
    recorder_stop(&r);
    assert(day(1,23,0).period.up==906);
    installed=false;
    start();
    advance(2);
    assert(scalar("SELECT max(seq) FROM usage_cursor WHERE device=23")==1);
    traffic(9,1,1);
    advance(301);
    assert(day(1,23,0).period.up==907);
    puts("PASS clean stop and restart");

    /* The limit of one batch. Existing devices keep their place. */
    for (int i=0;i<METER_MAX-1;i++) {
        char mac[13];
        snprintf(mac,sizeof mac,"02ABCE%06X",(unsigned)i&0xffffff);
        edit(ATTACH,2,4+i,1+(i<10 ? i : 100+i),mac);
    }
    advance(70);
    assert(rows==METER_MAX && r.state.excess==2);
    traffic(3,1,1);
    base=writes();
    advance(301);
    assert(writes()==base+1);
    edit(RETIRE,2,METER_MAX+3,0,NULL);
    advance(70);
    assert(rows==2 && !r.state.excess);
    recorder_stop(&r);
    puts("PASS 1024 device limit and account closure");

    /* History goes only when the owner set a limit, whole months at a time. */
    int today=(int)scalar("SELECT max(day) FROM usage_daily"),year=today/10000,month=today/100%100;
    static const char *const old="INSERT INTO usage_daily SELECT d,1,v,5,5 FROM "
        "(SELECT %d AS d UNION SELECT %d UNION SELECT %d UNION SELECT %d UNION SELECT %d),(SELECT 0 AS v UNION SELECT 11);"
        "INSERT INTO usage_gap VALUES(11,%d),(11,%d)";
    int past=year*12+month-1,days[5];
    /* Two years ago, first and last day of the month before the limit, the
     * first day that stays, and last month. */
    int ages[]={24,4,4,3,1},dates[]={5,1,28,1,9};
    for (int i=0;i<5;i++) days[i]=(past-ages[i])/12*10000+((past-ages[i])%12+1)*100+dates[i];
    char sql[600];
    snprintf(sql,sizeof sql,old,days[0],days[1],days[2],days[3],days[4],days[0],days[3]);
    sqlite3 *db;
    assert(!sqlite3_open("usage.db",&db) && !sqlite3_exec(db,sql,NULL,NULL,NULL) && !sqlite3_close(db));
    snprintf(sql,sizeof sql,"SELECT count(*) FROM usage_daily WHERE day<%d",days[4]+1);
    sqlite3_int64 kept=scalar(sql);
    start();
    advance(120);
    assert(kept>=10 && scalar(sql)==kept);
    recorder_stop(&r);
    start();
    r.months=3;
    snprintf(sql,sizeof sql,"SELECT count(*) FROM usage_daily WHERE day<%d",days[3]);
    advance(120);
    assert(!scalar(sql) && scalar("SELECT count(*) FROM usage_gap WHERE device=11")>=1);
    snprintf(sql,sizeof sql,"SELECT count(*) FROM usage_daily WHERE day IN (%d,%d)",days[3],days[4]);
    assert(scalar(sql)==4);
    snprintf(sql,sizeof sql,"SELECT count(*) FROM usage_gap WHERE day<%d",days[3]);
    assert(!scalar(sql) && scalar("SELECT max(day) FROM usage_daily")>=today && r.state.mode==TRAFFIC_RECORDING);
    recorder_stop(&r);
    puts("PASS history limit: off by default, whole months, newest days stay");

    /* Two-hour parts of the day, beside the daily totals. */
    assert(!unlink("hours.db"));
    start();
    advance((int)(hours_end(wall)-wall)+10);
    int64_t end=hours_end(wall);
    traffic(3,100,200);
    advance(2110);
    assert(r.state.mode==TRAFFIC_RECORDING);
    base=writes_of("hours.db");
    advance(600);
    assert(writes_of("hours.db")==base); /* Not with every batch. */
    advance((int)(end-1-wall));
    assert(writes_of("hours.db")<=base+3);
    traffic(3,1,2);
    advance(1);
    assert(r.last==end); /* An extra reading at the exact end of the part. */
    base=writes_of("hours.db");
    traffic(3,10,20);
    advance(600);
    assert(writes_of("hours.db")==base);
    int part=(int)((end-1+21600)%86400/7200),next=(part+1)%12;
    snprintf(sql,sizeof sql,"SELECT group_concat(slot||' '||customer||' '||up||' '||down,',')='%d 0 0 0,%d 1 101 202' FROM "
        "(SELECT * FROM hour WHERE slot=%d AND customer<2 ORDER BY customer)",part,part,part);
    assert(hourly(sql)==1);
    recorder_stop(&r); /* A clean stop saves the rest. */
    snprintf(sql,sizeof sql,"SELECT up*1000+down FROM hour WHERE slot=%d AND customer=1",next);
    assert(hourly(sql)==10020);
    puts("PASS usage by two-hour part: exact end, few writes, clean stop");

    /* It stays eight days, and nothing that happens to it touches the totals. */
    assert(!sqlite3_open("hours.db",&db) && !sqlite3_exec(db,
        "INSERT INTO hour SELECT strftime('%Y%m%d',date(printf('%d-%02d-%02d',d/10000,d/100%100,d%100),v||' days')),1,5,1,1 "
        "FROM (SELECT max(day) AS d FROM hour),(SELECT -9 AS v UNION SELECT -8 UNION SELECT -7 UNION SELECT -1)",
        NULL,NULL,NULL) && !sqlite3_close(db));
    start();
    advance(2);
    traffic(3,1,1);
    advance(1900);
    sqlite3_int64 held=hourly("SELECT count(*) FROM hour WHERE customer=5");
    assert(held==2 || held==1); /* One less if a new day began meanwhile. */
    uint64_t up=day(1,0,0).period.up;
    int junk=open("junk",O_CREAT|O_WRONLY,0600);
    assert(junk>=0 && write(junk,"not a database",14)==14 && !close(junk) && !rename("junk","hours.db"));
    advance(2);
    traffic(3,7,7);
    advance(3900);
    recorder_stop(&r);
    struct stat other_file;
    assert(day(1,0,0).period.up>=7 && (day(1,0,0).period.up==up+7 || day(1,0,-1).period.up>=up));
    assert(!stat("hours.db",&other_file) && other_file.st_size==14 && !unlink("hours.db"));
    puts("PASS usage by part: eight days, a foreign file is left alone and totals go on");

    /* Never replace a file that is not ours. */
    int fd=open("foreign",O_CREAT|O_WRONLY,0600);
    assert(fd>=0 && write(fd,"not a database",14)==14 && !close(fd) && !rename("foreign","usage.db"));
    start();
    advance(3);
    assert(r.state.mode==TRAFFIC_STORAGE);
    recorder_stop(&r);
    struct stat st;
    assert(!stat("usage.db",&st) && st.st_size==14);
    puts("PASS unknown usage.db is refused and kept");
    return 0;
}
