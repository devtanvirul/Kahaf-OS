#define _GNU_SOURCE
#include "../../policy/pair.h"
#include "../../policy/scheduler.h"
#include "../../policy/usage_store.h"
#include "../../backend/registry.h"
#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/magic.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/vfs.h>
#include <unistd.h>

static int constrained;

static void check_mount(void)
{
    struct statfs fs;
    struct stat here,parent;
    assert(geteuid()!=0 && !stat(".",&here) && !stat("..",&parent));
    assert(here.st_dev!=parent.st_dev && here.st_uid==geteuid() && !(here.st_mode&0077));
    assert(!statfs(".",&fs) && fs.f_type==TMPFS_MAGIC && fs.f_bsize>0);
    assert(fs.f_blocks>0 && fs.f_blocks<=4*1024*1024/(unsigned long)fs.f_bsize);
}

/* Only the isolated test links this observer. Every rename is real. */
int __real_renameat2(int,const char *,int,const char *,unsigned);
int __wrap_renameat2(int a,const char *from,int b,const char *to,unsigned flags)
{
    int rc=__real_renameat2(a,from,b,to,flags);
    if (rc || constrained!=1 || strncmp(to,"work_",5)) return rc;
    check_mount();
    int fd=open("pressure",O_CREAT|O_EXCL|O_NOFOLLOW|O_WRONLY,0600);
    assert(fd>=0);
    char block[4096]={1};
    for (int i=0;i<1025;i++) {
        ssize_t n=write(fd,block,sizeof block);
        if (n<0) {
            assert(errno==ENOSPC);
            constrained=2;
            break;
        }
        assert(n>0);
    }
    assert(!close(fd) && constrained==2);
    return rc;
}

int main(int argc,char **argv)
{
    assert(argc==2 && !chdir(argv[1]));
    check_mount();
    umask(0077);
    sqlite3 *db=NULL;
    assert(!store_open("billing.db",true,&db) && !registry_upgrade(db));
    ChangeSet c={ENROLL,1,0,1,0,20261231,"Private","",NULL,1,
                 {20261231,31,5,500,0,false,false}};
    assert(!registry_change(db,&c));
    c.change=ATTACH;
    c.expected=1;
    c.request=2;
    c.device=11;
    c.mac="02ABCD000001";
    assert(!registry_change(db,&c) && !sqlite3_close(db));
    sqlite3 *reg=NULL;
    assert(!sqlite3_open_v2("billing.db",&reg,SQLITE_OPEN_READONLY,NULL));
    assert(!sqlite3_open("usage.db",&db) && !schedule_init(db) && usage_upgrade(db));
    const sqlite3_int64 stamp=1798739900;
    Counter row={11,2,c.mac,1,1,0,0};
    assert(!collect_usage(db,reg,stamp-1,&row,1));
    row.sequence++;
    row.up=431;
    row.down=723;
    assert(!collect_usage(db,reg,stamp,&row,1));
    assert(!sqlite3_close(db) && !sqlite3_close(reg));
    HistorySummary h={0};
    assert(!pair_snapshot("baseline",stamp,&h) && h.up==431 && h.down==723);
    constrained=1;
    assert(pair_snapshot("retry",stamp,&h)==DB_ERROR && constrained==2);
    struct stat st;
    assert(lstat("retry",&st)<0 && errno==ENOENT);
    PairSpace space;
    assert(pair_preflight(NULL,"retry",&space)==RANGE_ERROR);
    assert(!unlink("pressure"));
    assert(!pair_snapshot("retry",stamp,&h) && h.up==431 && h.down==723);
    const char *names[]={"baseline","retry"};
    for (int i=0;i<2;i++) {
        PairReview *r=NULL;
        PairImpact v;
        assert(!pair_review(names[i],stamp,&r,&v));
        assert(v.current.up==431 && v.saved.down==723 && !v.devices.changed &&
               !v.accounts.changed && !v.billing.ledger.changed && !pair_recheck(r,stamp));
        pair_close(r);
    }
    puts("PASS real ENOSPC on private bounded tmpfs, failed publication, retained backup and fresh retry");
}
