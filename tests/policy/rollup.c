#include "../../policy/rollup.h"
#include <assert.h>
#include <inttypes.h>
#include <stdio.h>
#include <sys/wait.h>
#include <unistd.h>

static sqlite3 *open_lab(const char *path)
{
    sqlite3 *db=NULL;
    assert(!sqlite3_open(path,&db));
    assert(!rollup_init(db));
    return db;
}

static void expect(sqlite3 *db,int day,int customer,int device,int64_t up,int64_t down)
{
    sqlite3_stmt *q=NULL;
    assert(!sqlite3_prepare_v2(db,"SELECT up,down FROM usage_daily WHERE day=? AND customer=? AND device=?",
                               -1,&q,NULL));
    assert(!sqlite3_bind_int(q,1,day));
    assert(!sqlite3_bind_int(q,2,customer));
    assert(!sqlite3_bind_int(q,3,device));
    if (up<0) assert(sqlite3_step(q)==SQLITE_DONE);
    else {
        assert(sqlite3_step(q)==SQLITE_ROW);
        assert(sqlite3_column_int64(q,0)==up && sqlite3_column_int64(q,1)==down);
    }
    assert(!sqlite3_finalize(q));
}

static int cut(void *unused)
{
    (void)unused;
    _exit(77);
}

static void regression(const char *path)
{
    int a=20240229,b=20240301;
    DeviceReading rows[]={{11,{2,1,1,10,50}},{12,{2,1,1,30,60}},{13,{5,1,1,4,9}}};
    sqlite3 *db=open_lab(path);
    assert(rollup_apply(db,20230229,rows,3));
    assert(rollup_apply(db,20240230,rows,3));
    assert(rollup_apply(db,a,rows,USAGE_BATCH+1));
    assert(!rollup_apply(db,a,rows,3));
    assert(!sqlite3_close(db));
    db=open_lab(path);
    assert(!rollup_apply(db,a,rows,3));
    expect(db,a,2,0,40,110);
    expect(db,a,5,0,4,9);
    assert(rollup_apply(db,b,rows,3));
    rows[0].sample=(UsageSample){2,1,2,15,57};
    rows[1].sample=(UsageSample){2,1,2,29,63};
    assert(rollup_apply(db,a,rows,2));
    expect(db,a,2,11,10,50);
    expect(db,a,2,0,40,110);
    rows[1].sample=(UsageSample){2,2,1,3,5};
    assert(!sqlite3_close(db));

    pid_t child=fork();
    assert(child>=0);
    if (!child) {
        db=open_lab(path);
        sqlite3_commit_hook(db,cut,NULL);
        rollup_apply(db,a,rows,2);
        _exit(1);
    }
    int status;
    assert(waitpid(child,&status,0)==child && WIFEXITED(status) && WEXITSTATUS(status)==77);
    db=open_lab(path);
    expect(db,a,2,0,40,110);
    sqlite3 *other=open_lab(path);
    assert(!sqlite3_exec(other,"BEGIN IMMEDIATE",NULL,NULL,NULL));
    assert(rollup_apply(db,a,rows,2)==SQLITE_BUSY);
    assert(!sqlite3_exec(other,"ROLLBACK; BEGIN; SELECT * FROM usage_cursor",NULL,NULL,NULL));
    /* A reader permits the write but prevents COMMIT in rollback-journal mode. */
    assert(rollup_apply(db,a,rows,2)==SQLITE_BUSY);
    assert(sqlite3_get_autocommit(db));
    assert(!sqlite3_close(other));
    expect(db,a,2,0,40,110);
    assert(!rollup_apply(db,a,rows,2));
    expect(db,a,2,0,48,122);
    expect(db,a,2,11,15,57);
    expect(db,a,2,12,33,65);
    DeviceReading bad[]={{0,{2,1,1,1,1}},{11,{5,2,1,1,1}},{12,{2,1,9,99,99}},
                         {11,{2,1,2,16,57}},{14,{2,1,1,UINT64_MAX,1}},
                         {14,{2,1,1,1,INT64_MAX}},{14,{2,1,1,INT64_MAX,1}}};
    for (size_t i=0;i<sizeof bad/sizeof *bad;i++) assert(rollup_apply(db,a,&bad[i],1));
    expect(db,a,2,14,-1,0);
    expect(db,a,2,0,48,122);
    rows[0].sample=(UsageSample){2,1,3,16,70};
    rows[1]=(DeviceReading){14,{2,1,1,8,1}};
    rows[2]=rows[1];
    assert(rollup_apply(db,b,rows,3));
    assert(!rollup_apply(db,b,rows,2));
    DeviceReading late={15,{5,1,1,1,1}};
    assert(rollup_apply(db,a,&late,1));
    assert(!sqlite3_close(db));
    db=open_lab(path);
    expect(db,a,2,0,48,122);
    expect(db,b,2,0,9,14);
    expect(db,b,2,11,1,13);
    expect(db,b,2,14,8,1);
    expect(db,b,5,0,-1,0);
    assert(!sqlite3_close(db));
    puts("PASS durable multi-device totals, replay, reset, cut, lock, overflow and day boundary");
}

int main(int argc,char **argv)
{
    assert(argc==2 || argc==3);
    if (argc==2) regression(argv[1]);
    else {
        /* Guest reports one measured interval per fixture station. */
        DeviceReading rows[]={{3,{2,1,1,0,0}},{6,{5,1,1,0,0}}};
        for (int i=0;i<2;i++) {
            UsageSample *s=&rows[i].sample;
            int id;
            assert(scanf("%d %" SCNu64 " %" SCNu64,&id,&s->up,&s->down)==3);
            assert(id==(int)s->customer);
        }
        char extra;
        assert(scanf(" %c",&extra)==EOF);
        for (int i=0;i<2;i++) {
            sqlite3 *db=open_lab(argv[1]);
            assert(!rollup_apply(db,20261221,rows,2));
            expect(db,20261221,2,0,276,476);
            expect(db,20261221,2,3,276,476);
            expect(db,20261221,5,0,676,876);
            expect(db,20261221,5,6,676,876);
            assert(!sqlite3_close(db));
        }
        puts("PASS OpenWrt measurements persisted and replayed on host");
    }
    return 0;
}
