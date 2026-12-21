#define _POSIX_C_SOURCE 200809L
#include "../../policy/scheduler.h"
#include "../../backend/registry.h"
#include <assert.h>
#include <stdio.h>
#include <sys/wait.h>
#include <unistd.h>
#include <time.h>

static const sqlite3_int64 midnight=1798740000;
static const char *one="02ABCD000001",*two="02ABCD000002",*three="02ABCD000003";
static sqlite3 *db,*registry;
static const char *source_path,*ledger_path;
static int calls;
static Snapshot sample;

static int read_sample(void *ctx,sqlite3_int64 requested,Snapshot *out)
{
    assert(ctx==&sample);
    calls++;
    if (!sample.stamp) return SQLITE_NOTFOUND;
    assert(requested==sample.stamp || requested==midnight);
    *out=sample;
    return SQLITE_OK;
}

static void open_lab(void)
{
    assert(!sqlite3_open(ledger_path,&db));
    assert(!schedule_init(db));
    assert(!sqlite3_open_v2(source_path,&registry,SQLITE_OPEN_READONLY,NULL));
}

static void close_lab(void)
{
    assert(!sqlite3_close(db) && !sqlite3_close(registry));
}

static void edit(enum Change op,int version,int device,const char *mac)
{
    sqlite3 *writer=NULL;
    assert(!store_open(source_path,op==ENROLL,&writer));
    if (op==ENROLL) assert(!registry_upgrade(writer));
    ChangeSet c={op,1,version,version+1,device,20261231,"Lab","01700",mac,3,
                 {20261231,31,5,500,0,false,false}};
    assert(!registry_change(writer,&c));
    assert(!sqlite3_close(writer));
}

static sqlite3_int64 scalar(const char *sql)
{
    sqlite3_stmt *q=NULL;
    assert(!sqlite3_prepare_v2(db,sql,-1,&q,NULL));
    assert(sqlite3_step(q)==SQLITE_ROW);
    sqlite3_int64 n=sqlite3_column_int64(q,0);
    assert(!sqlite3_finalize(q));
    return n;
}

static void cut(sqlite3_context *ctx,int argc,sqlite3_value **argv)
{
    (void)ctx;
    (void)argc;
    (void)argv;
    _exit(77);
}

static void snapshot(int offset,int seq,int bytes)
{
    sample=(Snapshot){midnight+offset,2,{
        {11,2,one,1,seq,bytes,2*bytes},
        {12,3,two,1,seq,3*bytes,4*bytes}}};
}

static int tick(int offset,bool force)
{
    return usage_tick(db,registry,midnight+offset,force,read_sample,&sample);
}

int main(int argc,char **argv)
{
    assert(argc==3);
    source_path=argv[1];
    ledger_path=argv[2];
    edit(ENROLL,0,0,NULL);
    edit(ATTACH,1,11,one);
    edit(ATTACH,2,12,two);
    open_lab();
    /* A fresh ledger requests a baseline immediately, without inventing one. */
    assert(usage_wait_tick(db,registry,read_sample,&sample)==SQLITE_NOTFOUND);
    assert(calls==1);
    calls=0;
    /* Exercise the absolute wait with one second left on a synthetic deadline.
     * An intervening Dhaka midnight may require immediate archive lookup. */
    struct timespec clock;
    assert(!clock_gettime(CLOCK_REALTIME,&clock));
    sqlite3_stmt *seed=NULL;
    assert(!sqlite3_prepare_v2(db,"INSERT INTO usage_source VALUES(11,2,?)",-1,&seed,NULL));
    assert(!sqlite3_bind_int64(seed,1,clock.tv_sec-299));
    assert(sqlite3_step(seed)==SQLITE_DONE && !sqlite3_finalize(seed));
    assert(usage_wait_tick(db,registry,read_sample,&sample)==SQLITE_NOTFOUND);
    assert(calls==1);
    calls=0;
    assert(!sqlite3_exec(db,"DELETE FROM usage_source",NULL,NULL,NULL));
    puts("PASS absolute scheduler wakeup requested the due reading");
    snapshot(-350,1,0);
    assert(!tick(-350,false));
    sqlite3_int64 due;
    assert(!usage_next(db,midnight-349,&due) && due==midnight-50);
    assert(!tick(-51,false) && calls==1);
    assert(tick(-351,false)==SQLITE_RANGE);
    close_lab();

    /* Cut after writing totals but before acknowledging the durable sample. */
    pid_t child=fork();
    assert(child>=0);
    if (!child) {
        open_lab();
        assert(!sqlite3_create_function(db,"cut",0,SQLITE_UTF8,NULL,cut,NULL,NULL));
        assert(!sqlite3_exec(db,"CREATE TEMP TRIGGER crash BEFORE DELETE ON usage_pending "
            "BEGIN SELECT cut(); END",NULL,NULL,NULL));
        snapshot(-50,2,10);
        tick(-50,false);
        _exit(1);
    }
    int status;
    assert(waitpid(child,&status,0)==child && WIFEXITED(status) && WEXITSTATUS(status)==77);
    open_lab();
    assert(scalar("SELECT count(*) FROM usage_pending")==2);
    assert(scalar("SELECT sum(up) FROM usage_daily")==0);
    assert(!usage_next(db,midnight-49,&due) && due==midnight-49);
    assert(!tick(-49,false) && calls==1);
    assert(!usage_drain(db,registry));
    assert(!scalar("SELECT count(*) FROM usage_pending"));
    assert(scalar("SELECT up FROM usage_daily WHERE device=0")==40);
    assert(!usage_next(db,midnight-1,&due) && due==midnight);

    sample.stamp=0;
    assert(tick(15,false)==SQLITE_NOTFOUND);
    snapshot(15,3,18);
    assert(tick(15,false)==SQLITE_NOTFOUND);
    snapshot(0,3,15);
    sample.count=1;
    assert(tick(15,false)==SQLITE_CONSTRAINT);
    sample.count=2;
    assert(tick(15,false)==SQLITE_BUSY);
    assert(scalar("SELECT up FROM usage_daily WHERE day=20261231 AND device=0")==60);
    assert(scalar("SELECT down FROM usage_daily WHERE day=20261231 AND device=0")==90);
    snapshot(15,4,18);
    assert(!tick(15,true));
    assert(scalar("SELECT up FROM usage_daily WHERE day=20270101 AND device=0")==12);
    /* Close before replacing the binding. The replacement starts at zero. */
    edit(REPLACE_MAC,3,11,three);
    snapshot(16,5,19);
    assert(tick(16,true)==SQLITE_CONSTRAINT);
    assert(!scalar("SELECT count(*) FROM usage_pending"));
    sample.rows[0]=(Counter){11,4,three,2,1,0,0};
    assert(!tick(16,true));
    snapshot(316,6,21);
    sample.rows[0]=(Counter){11,4,three,2,2,5,8};
    assert(!tick(316,false));
    assert(!tick(316,true));
    assert(scalar("SELECT up FROM usage_daily WHERE day=20270101 AND device=0")==26);
    assert(scalar("SELECT down FROM usage_daily WHERE day=20270101 AND device=0")==38);
    assert(scalar("SELECT count(*) FROM usage_pending")==0);
    close_lab();
    puts("PASS scheduled capture, interrupted delivery, exact midnight recovery and final reading");
}
