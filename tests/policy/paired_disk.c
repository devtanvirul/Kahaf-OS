#define _GNU_SOURCE
/* Disposable guest only. Does not select or mount a storage device. */
#include "../../policy/pair.h"
#include "../../policy/scheduler.h"
#include "../../policy/usage_store.h"
#include "../../backend/registry.h"
#include <assert.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static const sqlite3_int64 stamp=1798739900;
static int stop_at_publication,stop_at_scope;

int __real_renameat2(int,const char *,int,const char *,unsigned);
int __wrap_renameat2(int a,const char *from,int b,const char *to,unsigned flags)
{
    if (!strcmp(to,"retained-pair") && strcmp(from,"standby")) {
        assert(flags==RENAME_NOREPLACE);
        const char *names[]={"billing.db","usage.db"};
        for (int i=0;i<2;i++) {
            sqlite3 *writer=NULL;
            assert(!sqlite3_open_v2(names[i],&writer,SQLITE_OPEN_READWRITE,NULL));
            assert(sqlite3_exec(writer,"BEGIN EXCLUSIVE",NULL,NULL,NULL)==SQLITE_BUSY);
            assert(!sqlite3_close(writer));
        }
        if (stop_at_scope) {
            assert(!strncmp(from,"work_",5));
            sync();
            puts("CUT_SCOPE_STAGED");
            assert(!fflush(stdout));
            for (;;) pause();
        }
    }
    if (stop_at_publication && !strcmp(to,"rehearsal")) {
        assert(!strncmp(from,"work_",5) && flags==RENAME_NOREPLACE);
        sync();
        puts("CUT_PAIR_STAGED");
        assert(!fflush(stdout));
        for (;;) pause();
    }
    return __real_renameat2(a,from,b,to,flags);
}

static void prepare(void)
{
    sqlite3 *db=NULL,*reg=NULL,*usage=NULL;
    assert(!store_open("billing.db",true,&db) && !registry_upgrade(db));
    ChangeSet c={ENROLL,1,0,1,0,20261231,"Paired","",NULL,1,
                 {20261231,31,5,500,0,false,false}};
    assert(!registry_change(db,&c));
    c.change=ATTACH;
    c.expected=1;
    c.request=2;
    c.device=11;
    c.mac="02ABCD000001";
    assert(!registry_change(db,&c));
    assert(!sqlite3_open_v2("billing.db",&reg,SQLITE_OPEN_READONLY,NULL));
    assert(!sqlite3_open("usage.db",&usage) && !schedule_init(usage) && usage_upgrade(usage));
    Counter row={11,2,c.mac,1,1,0,0};
    assert(!collect_usage(usage,reg,stamp-2,&row,1));
    row.sequence++;
    row.up=9007199254740993ULL;
    row.down=55;
    assert(!collect_usage(usage,reg,stamp-1,&row,1));
    HistorySummary h;
    assert(!pair_snapshot("prior",stamp,&h) && h.up==row.up && h.down==55);
    Entry e;
    assert(!store_apply(db,1,0,10,20261231,PAY,1250,AUTO,&e));
    row.sequence++;
    row.up+=10;
    row.down+=22;
    assert(!collect_usage(usage,reg,stamp,&row,1));
    assert(!sqlite3_close(usage) && !sqlite3_close(reg) && !sqlite3_close(db));
    assert(!pair_snapshot("standby",stamp,&h) && h.up==row.up && h.down==77);
    TrafficReview *scope=NULL;
    TrafficImpact impact;
    TrafficSelection item={11,1};
    assert(!traffic_review(SELECT_DEVICES,&item,1,stamp,&scope,&impact));
    assert(impact.removed_days==1 && impact.affected.up==row.up && impact.affected.down==77);
    assert(!traffic_stage(scope,stamp) && traffic_stage(scope,stamp)==BAD_INPUT);
    traffic_close(scope);
}

static PairReview *inspect(const char *name,int prior)
{
    PairReview *r=NULL;
    PairImpact v;
    assert(!pair_review(name,stamp,&r,&v));
    assert(v.billing.current_taka==1250 && v.billing.candidate_taka==(prior ? 0u : 1250u));
    assert(v.current.up==9007199254741003ULL && v.current.down==77);
    assert(v.saved.up==(prior ? 9007199254740993ULL : 9007199254741003ULL));
    assert(v.saved.down==(prior ? 55u : 77u) && v.saved.device_rows==1);
    assert(v.devices.changed==(unsigned)prior && v.billing.ledger.removed==(unsigned)prior);
    assert(!pair_recheck(r,stamp));
    return r;
}

static void verify_orphan(int expected)
{
    DIR *d=opendir(".");
    assert(d);
    int count=0;
    struct dirent *e;
    while ((e=readdir(d))) {
        if (strncmp(e->d_name,"work_",5)) continue;
        struct stat st;
        assert(!fstatat(dirfd(d),e->d_name,&st,AT_SYMLINK_NOFOLLOW));
        assert(S_ISDIR(st.st_mode) && !(st.st_mode&0077));
        PairReview *r=NULL;
        PairImpact v;
        assert(pair_review(e->d_name,stamp,&r,&v)==BAD_INPUT && !r);
        count++;
    }
    assert(!closedir(d) && count==expected);
}

static void verify_scope(const char *name)
{
    PairImpact v;
    PairReview *r=NULL;
    assert(!pair_review(name,stamp,&r,&v));
    assert(v.current.up==9007199254741003ULL && v.current.down==77);
    assert(!v.saved.device_rows && !v.saved.days_by_customer && !v.saved.up && !v.saved.down);
    assert(v.accounts.removed==1 && v.devices.removed==1);
    assert(v.billing.current_taka==1250 && v.billing.candidate_taka==1250 &&
           !v.billing.ledger.removed && !v.billing.ledger.changed && !v.billing.ledger.added);
    assert(!pair_recheck(r,stamp));
    pair_close(r);
}

static void stage_scope(void)
{
    TrafficSelection item={11,1};
    TrafficImpact v;
    TrafficReview *r=NULL;
    assert(!traffic_review(SELECT_DEVICES,&item,1,stamp,&r,&v));
    assert(!traffic_stage(r,stamp) && !stop_at_scope);
    traffic_close(r);
}

static void exchange_copies(void)
{
    assert(!renameat2(AT_FDCWD,"standby",AT_FDCWD,"retained-pair",RENAME_EXCHANGE));
    int fd=open(".",O_DIRECTORY|O_RDONLY|O_CLOEXEC);
    assert(fd>=0 && !fsync(fd) && !close(fd));
}

int main(int argc,char **argv)
{
    assert(argc==2);
    umask(0077);
    if (!strcmp(argv[1],"prepare")) {
        assert(!mkdir("paired",0700) && !chdir("paired"));
        prepare();
        return 0;
    }
    assert(!chdir("paired"));
    struct stat st;
    assert(lstat("rehearsal",&st)<0 && errno==ENOENT);
    if (!strcmp(argv[1],"scope-cut")) {
        verify_orphan(1);
        verify_scope("retained-pair");
        assert(!renameat2(AT_FDCWD,"retained-pair",AT_FDCWD,"saved-scope",RENAME_NOREPLACE));
        stop_at_scope=1;
        stage_scope();
        return 1;
    }
    if (!strcmp(argv[1],"exchange")) {
        verify_orphan(2);
        assert(lstat("retained-pair",&st)<0 && errno==ENOENT);
        verify_scope("saved-scope");
        pair_close(inspect("standby",0));
        stage_scope();
        verify_scope("retained-pair");
        exchange_copies();
        sync();
        puts("CUT_SCOPE_EXCHANGED");
        assert(!fflush(stdout));
        for (;;) pause();
    }
    if (!strcmp(argv[1],"verify")) {
        verify_scope("standby");
        pair_close(inspect("retained-pair",0));
        exchange_copies();
    }
    pair_close(inspect("standby",0));
    PairReview *r=inspect("prior",1);
    stop_at_publication=!strcmp(argv[1],"cut");
    if (!stop_at_publication) {
        assert(!strcmp(argv[1],"verify"));
        verify_orphan(2);
    }
    HistorySummary h;
    assert(!pair_rehearse(r,stamp,&h) && !stop_at_publication);
    pair_close(r);
    pair_close(inspect("rehearsal",1));
    pair_close(inspect("standby",0));
    verify_orphan(2);
    verify_scope("saved-scope");
    verify_scope("retained-pair");
    pair_close(inspect("standby",0));
    puts("PASS scoped interruption, retry, exchange restart and rollback");
    puts("PASS scoped pair retained receipt and original usage after restart");
    puts("PASS paired ext4 restart, orphan rejection, unchanged current stores and fresh offline retry");
}
