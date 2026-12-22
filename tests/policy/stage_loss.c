#define _GNU_SOURCE
#include "../../policy/pair.h"
#include <assert.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

/* Linked only into the disposable history test. Delegate every normal
 * rename to libc, including the inner ledger publication. */
enum Fault { NORMAL, LIMITED, HALF, INTERRUPTED, COLLIDE };
static enum Fault fault;
static int inner;
int __real_renameat2(int,const char *,int,const char *,unsigned);
int __wrap_renameat2(int a,const char *from,int b,const char *to,unsigned flags)
{
    if (fault==COLLIDE && !strcmp(to,"rehearsal")) {
        if (!inner || mkdir(to,0700)) _exit(84);
        int fd=open("rehearsal/existing",O_CREAT|O_EXCL|O_WRONLY|O_NOFOLLOW,0600);
        if (fd<0 || write(fd,"ours",4)!=4 || close(fd)) _exit(85);
    }
    if (fault==INTERRUPTED && !strcmp(to,"rehearsal")) {
        if (!inner || flags!=RENAME_NOREPLACE) _exit(80);
        _exit(77);
    }
    int rc=__real_renameat2(a,from,b,to,flags);
    if (!rc && fault!=NORMAL && !strncmp(to,"work_",5)) {
        inner=1;
        if (fault==HALF) _exit(78);
        if (fault==LIMITED) {
            /* Real kernel write-size restriction after ledger validation,
             * before scheduler schema creation. Only this child is limited. */
            struct rlimit limit={512,512};
            if (signal(SIGXFSZ,SIG_IGN)==SIG_ERR || setrlimit(RLIMIT_FSIZE,&limit)) _exit(81);
        }
    }
    return rc;
}

static void fail_stage(enum Fault type,sqlite3_int64 stamp)
{
    pid_t pid=fork();
    assert(pid>=0);
    if (!pid) {
        PairReview *r=NULL;
        PairImpact v;
        HistorySummary h={0};
        if (pair_review("backup",stamp,&r,&v)) _exit(82);
        fault=type;
        int rc=pair_rehearse(r,stamp,&h);
        if (rc!=DB_ERROR || !inner || h.up || h.down || pair_recheck(r,stamp)!=BAD_INPUT) _exit(83);
        pair_close(r);
        _exit(0);
    }
    int status;
    assert(waitpid(pid,&status,0)==pid && WIFEXITED(status));
    assert(WEXITSTATUS(status)==(type==INTERRUPTED ? 77 : type==HALF ? 78 : 0));
    if (type==COLLIDE) {
        int fd=open("rehearsal/existing",O_RDONLY|O_NOFOLLOW);
        char data[5]={0};
        assert(fd>=0 && read(fd,data,sizeof data)==4 && !strcmp(data,"ours") && !close(fd));
        assert(!renameat2(AT_FDCWD,"rehearsal",AT_FDCWD,"existing-copy",RENAME_NOREPLACE));
    }
    struct stat st;
    assert(lstat("rehearsal",&st)<0 && errno==ENOENT);
}

static int abandoned(char work[30],const char *skip)
{
    DIR *dir=opendir(".");
    assert(dir);
    int count=0;
    struct dirent *e;
    while ((e=readdir(dir))) {
        if (strncmp(e->d_name,"work_",5)) continue;
        assert(strlen(e->d_name)==29 && strspn(e->d_name+5,"0123456789abcdef")==24);
        struct stat st;
        assert(!fstatat(dirfd(dir),e->d_name,&st,AT_SYMLINK_NOFOLLOW));
        assert(S_ISDIR(st.st_mode) && !(st.st_mode&0077) && st.st_uid==geteuid());
        if (skip && !strcmp(skip,e->d_name)) continue;
        memcpy(work,e->d_name,30);
        count++;
    }
    assert(!closedir(dir));
    return count;
}

void stage_loss(sqlite3_int64 stamp)
{
    char work[30]={0},path[64];
    assert(!abandoned(work,NULL));
    PairSpace space={0};
    assert(pair_space(4096,4097,4096,20,UINT64_MAX,&space)==RANGE_ERROR);
    assert(space.required==21*4096 && space.available==20*4096 && space.largest==4097);
    assert(!pair_space(4096,4097,4096,21,4097,&space));
    assert(pair_space(4096,4097,4096,21,4096,&space)==RANGE_ERROR);
    assert(pair_space(UINT64_MAX,1,1,UINT64_MAX,UINT64_MAX,&space)==RANGE_ERROR);
    assert(pair_space(1,1,2,UINT64_MAX,UINT64_MAX,&space)==RANGE_ERROR);
    assert(pair_space(1,1,0,1,1,&space)==BAD_INPUT);
    assert(!pair_preflight("backup","rehearsal",&space) && space.required<=space.available);
    assert(!abandoned(work,NULL) && access("rehearsal",F_OK));
    assert(!symlink("absent","rehearsal"));
    assert(pair_preflight("backup","rehearsal",&space)==EXISTS);
    assert(!unlink("rehearsal"));
    assert(pair_preflight("backup","../outside",&space)==BAD_INPUT);
    assert(!chmod("backup",0755));
    assert(pair_preflight("backup","rehearsal",&space)==BAD_INPUT);
    assert(!chmod("backup",0700));
    pid_t child=fork();
    assert(child>=0);
    if (!child) {
        struct rlimit limit={512,512};
        assert(!setrlimit(RLIMIT_FSIZE,&limit));
        assert(pair_preflight(NULL,"small",&space)==RANGE_ERROR);
        HistorySummary h={0};
        assert(pair_snapshot("small",stamp,&h)==RANGE_ERROR);
        _exit(0);
    }
    int status;
    assert(waitpid(child,&status,0)==child && WIFEXITED(status) && !WEXITSTATUS(status));
    assert(access("small",F_OK) && !abandoned(work,NULL));
    fail_stage(COLLIDE,stamp);
    assert(!abandoned(work,NULL));
    puts("PASS paired storage preflight, overflow, child file limit and late destination collision");
    fail_stage(LIMITED,stamp);
    assert(!abandoned(work,NULL));
    fail_stage(HALF,stamp);
    char partial[30]={0};
    assert(abandoned(partial,NULL)==1);
    snprintf(path,sizeof path,"%s/ledger.db",partial);
    struct stat half;
    assert(!lstat(path,&half) && S_ISREG(half.st_mode));
    snprintf(path,sizeof path,"%s/usage.db",partial);
    assert(lstat(path,&half)<0 && errno==ENOENT);
    PairReview *denied=NULL;
    PairImpact rejected;
    assert(pair_review(partial,stamp,&denied,&rejected)==BAD_INPUT && !denied);
    fail_stage(INTERRUPTED,stamp);
    assert(abandoned(work,partial)==1);
    PairReview *r=NULL;
    PairImpact v;
    HistorySummary h;
    assert(pair_review(work,stamp,&r,&v)==BAD_INPUT && !r);
    assert(pair_snapshot(work,stamp,&h)==BAD_INPUT);
    sqlite3 *reference=NULL;
    assert(!sqlite3_open_v2("billing.db",&reference,SQLITE_OPEN_READONLY|SQLITE_OPEN_NOFOLLOW,NULL));
    assert(pair_candidate(reference,work,"unexpected",stamp,&h)==BAD_INPUT);
    assert(!sqlite3_close(reference) && access("unexpected",F_OK));
    struct stat before[2];
    const char *files[]={"ledger.db","usage.db"};
    for (int i=0;i<2;i++) {
        snprintf(path,sizeof path,"%s/%s",work,files[i]);
        assert(!lstat(path,before+i) && S_ISREG(before[i].st_mode) && before[i].st_size>512);
    }
    assert(!pair_review("backup",stamp,&r,&v));
    assert(!pair_rehearse(r,stamp,&h) && h.up==v.saved.up && h.down==v.saved.down);
    pair_close(r);
    assert(!renameat2(AT_FDCWD,"rehearsal",AT_FDCWD,"retried",RENAME_NOREPLACE));
    for (int i=0;i<2;i++) {
        struct stat after;
        snprintf(path,sizeof path,"%s/%s",work,files[i]);
        assert(!lstat(path,&after) && before[i].st_ino==after.st_ino &&
               before[i].st_size==after.st_size);
        snprintf(path,sizeof path,"retried/%s",files[i]);
        assert(!lstat(path,&after) && before[i].st_ino!=after.st_ino);
    }
    snprintf(path,sizeof path,"%s/usage.db",partial);
    assert(lstat(path,&half)<0 && errno==ENOENT);
    snprintf(path,sizeof path,"%s/ledger.db",partial);
    assert(!lstat(path,&half) && S_ISREG(half.st_mode));
    puts("PASS child write limit, interrupted paired publication and independent retry without promoting work files");
}
