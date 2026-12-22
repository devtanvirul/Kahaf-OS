/* Encrypted backup files: round trip, altered input, and a stop at every
 * file system step of an import. Synthetic records only. */
#define _GNU_SOURCE
#include "../backend/registry.h"
#include "../policy/archive.h"
#include "../policy/clock.h"
#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/timex.h>
#include <sys/wait.h>
#include <unistd.h>

#define LIVE "billing.db"
#define PASS (const unsigned char *)"twelve chars"
static int countdown=-1;
static bool full,nostage;
static void step(void) { if (countdown>0 && !--countdown) _exit(9); }
int __real_renameat2(int,const char *,int,const char *,unsigned);
int __real_unlink(const char *);
int __real_rmdir(const char *);
int __real_mkdir(const char *,mode_t);
int __real_fsync(int);
ssize_t __real_write(int,const void *,size_t);
int __real_statvfs(const char *,struct statvfs *);
char *__real_mkdtemp(char *);
int __wrap_renameat2(int a,const char *x,int b,const char *y,unsigned f) { step(); return __real_renameat2(a,x,b,y,f); }
int __wrap_unlink(const char *x) { step(); return __real_unlink(x); }
int __wrap_rmdir(const char *x) { step(); return __real_rmdir(x); }
int __wrap_mkdir(const char *x,mode_t m) { step(); return __real_mkdir(x,m); }
int __wrap_fsync(int f) { step(); return __real_fsync(f); }
ssize_t __wrap_write(int f,const void *p,size_t n) { step(); return __real_write(f,p,n); }
char *__wrap_mkdtemp(char *t) { step(); if (nostage) { errno=ENOSPC; return NULL; } return __real_mkdtemp(t); }
int __wrap_statvfs(const char *p,struct statvfs *s)
{
    int rc=__real_statvfs(p,s);
    if (full) s->f_bavail=8;
    return rc;
}

typedef struct { unsigned char header[ARCHIVE_HEADER],part[64][ARCHIVE_SEALED]; size_t size[64]; uint32_t count; } File;
static File good,bad,other;
static sqlite3 *live;

static sqlite3 *load(const char *path)
{
    sqlite3 *db=NULL;
    assert(store_open(path,false,&db)==OK);
    return db;
}

static int people(int slot)
{
    char path[64];
    if (!backup_path(slot,path)) return 0;
    sqlite3 *db=load(path);
    sqlite3_stmt *s=NULL;
    assert(!sqlite3_prepare_v2(db,"SELECT count(*) FROM customer",-1,&s,NULL) && sqlite3_step(s)==SQLITE_ROW);
    int n=sqlite3_column_int(s,0);
    sqlite3_finalize(s);
    assert(!sqlite3_close(db));
    return n;
}

static void enroll(int id)
{
    ChangeSet c={.change=ENROLL,.customer=id,.request=1,.day=20260101,.name="Test",
        .phone="",.cap=2,.plan={.fee=500,.end=20260131,.anchor=31,.grace=5}};
    assert(registry_change(live,&c)==OK);
}

static void save(int slot,File *f)
{
    Archive a={0};
    memset(f,0,sizeof *f);
    assert(archive_export(&a,slot,PASS,12)==OK && a.open);
    memcpy(f->header,a.header,ARCHIVE_HEADER);
    f->count=a.count;
    assert(f->count>1 && f->count<=64);
    for (uint32_t i=0;i<f->count;i++) assert((f->size[i]=archive_read(&a,i,f->part[i])));
    /* The key is gone with the last part. */
    Archive zero={0};
    assert(!memcmp(&a,&zero,sizeof a));
}

static bool gone(void)
{
    return access("import-part",F_OK) && access("import-new",F_OK) &&
        !system("test -z \"$(ls -d .stage-* 2>/dev/null)\"");
}

/* 1 stored, 0 read but refused, otherwise the error. */
static int put(const File *f,uint32_t count,bool replace,const char *pass)
{
    Archive a={0};
    enum ArchiveResult result=ARCHIVE_MORE;
    int rc=archive_import(&a,f->header,replace,(const unsigned char *)pass,strlen(pass));
    for (uint32_t i=0;!rc && i<count;i++) {
        assert(result==ARCHIVE_MORE);
        rc=archive_write(&a,i,f->part[i],f->size[i],live,&result);
    }
    if (rc) assert(!a.open);
    else if (a.open) { archive_close(&a); rc=MISSING; }
    else rc=result==ARCHIVE_SAVED ? 1 : 0;
    assert(gone());
    return rc;
}

static void refuse(int before)
{
    assert(put(&bad,bad.count,true,"twelve chars")==BAD_INPUT && people(5)==before);
    bad=good;
}

static void seal_raw(const char *path,File *f)
{
    /* Any private file can sit in a slot. Skip only the export check. */
    assert(!system("rm -rf backup-3 && mkdir -m 700 backup-3"));
    char cmd[160];
    snprintf(cmd,sizeof cmd,"cp %s backup-3/ledger.db && chmod 600 backup-3/ledger.db",path);
    assert(!system(cmd));
    save(3,f);
    assert(!system("rm -rf backup-3"));
}

int main(int argc,char **argv)
{
    assert(argc==2 && !chdir(argv[1]));
    umask(0077);
    assert(!mkdir("base",0700) && !chdir("base"));
    assert(store_open(LIVE,true,&live)==OK && registry_upgrade(live)==OK);
    assert(clock_latest(live)==-1); /* No rate table yet. */
    assert(!sqlite3_exec(live,"CREATE TABLE customer_rates(day INTEGER)",NULL,NULL,NULL) && !clock_latest(live));
    enroll(1);
    assert(clock_latest(live)==20260101);
    assert(!sqlite3_exec(live,"INSERT INTO customer_rates VALUES(20260203)",NULL,NULL,NULL) && clock_latest(live)==20260203);
    assert(clock_state(false,20260301,20260203)==CLOCK_UNSET && clock_state(true,20260202,20260203)==CLOCK_EARLY);
    assert(clock_state(true,20260203,20260203)==CLOCK_READY && clock_state(true,20260203,0)==CLOCK_READY);
    /* This build has no probe override, so it must agree with the kernel. */
    struct timex t={.modes=0};
    assert(adjtimex(&t)>=0);
    assert(clock_disciplined()==(!(t.status&STA_CLOCKERR) && ((t.status&STA_PLL) || !(t.status&STA_UNSYNC))));

    assert(!sqlite3_exec(live,"CREATE TABLE filler(x TEXT); INSERT INTO filler VALUES(hex(zeroblob(40000)))",NULL,NULL,NULL));
    assert(backup_create(live,LIVE)==OK);
    enroll(2);
    assert(backup_create(live,LIVE)==OK);
    enroll(3);
    struct timespec old[2]={{.tv_sec=1700000000},{.tv_sec=1700000000}};
    assert(!utimensat(AT_FDCWD,"backup-2/ledger.db",old,0));

    Archive a={0};
    assert(archive_export(&a,2,(const unsigned char *)"eleven char",11)==BAD_INPUT);
    assert(archive_export(&a,2,(const unsigned char *)"বাংলা পাস",strlen("বাংলা পাস"))==BAD_INPUT);
    assert(archive_export(&a,2,(const unsigned char *)"twelve\0chars",12)==BAD_INPUT);
    assert(archive_export(&a,3,PASS,12)==MISSING && archive_export(&a,0,PASS,12)==MISSING);
    save(2,&good);
    save(1,&other);
    assert(memcmp(good.header+24,other.header+24,16) && !memcmp(good.header,"KAHAFBK\1",8));
    for (uint32_t i=0;i<good.count;i++) assert(!memmem(good.part[i],good.size[i],"filler",6));
    unsigned char scratch[ARCHIVE_SEALED];
    assert(archive_export(&a,2,PASS,12)==OK && archive_export(&a,2,PASS,12)==BAD_INPUT);
    assert(archive_read(&a,0,scratch) && !archive_read(&a,0,scratch) && !a.open);

    /* Import never touches the rotating copies and never replaces silently. */
    assert(put(&good,good.count,false,"twelve chars")==1 && people(5)==1 && people(1)==2 && people(2)==1);
    BackupInfo info[BACKUP_COUNT];
    backups_list(info);
    assert(info[4].saved==1700000000 && info[4].bytes>0);
    assert(put(&other,other.count,false,"twelve chars")==BAD_INPUT && people(5)==1);
    assert(put(&other,other.count,true,"twelve chars")==1 && people(5)==2);

    bad=good;
    assert(put(&good,good.count,true,"twelve charz")==BAD_INPUT && people(5)==2);
    assert(put(&good,good.count,true,"short")==BAD_INPUT);
    assert(put(&good,good.count-1,true,"twelve chars")==MISSING && people(5)==2);
    size_t at[]={0,7,8,14,16,23,24,39};
    for (size_t i=0;i<sizeof at/sizeof *at;i++) { bad.header[at[i]]^=1; refuse(2); }
    bad.part[0][9]^=1; refuse(2);
    bad.part[bad.count-1][bad.size[bad.count-1]-1]^=1; refuse(2);
    memcpy(bad.part[1],good.part[2],ARCHIVE_SEALED); refuse(2);
    memcpy(bad.part[1],other.part[1],ARCHIVE_SEALED); refuse(2);
    bad.size[1]--; refuse(2);
    /* Size claims: empty, over the limit, and one page too many. */
    memset(bad.header+8,0,8); refuse(2);
    bad.header[12]=1; bad.header[13]=0; bad.header[14]=2; refuse(2);
    memset(bad.header+8,0x7f,8); refuse(2);

    /* Correctly encrypted, but not a usable store for this version. */
    File odd;
    assert(!system("cp " LIVE " ../odd.db"));
    sqlite3 *db=load("../odd.db");
    assert(!sqlite3_exec(db,"CREATE TABLE extra(x)",NULL,NULL,NULL) && !sqlite3_close(db));
    seal_raw("../odd.db",&odd);
    assert(put(&odd,odd.count,true,"twelve chars")==0 && people(5)==2);
    assert(!system("rm ../odd.db && cp " LIVE " ../odd.db"));
    db=load("../odd.db");
    assert(!sqlite3_exec(db,"PRAGMA journal_mode=WAL",NULL,NULL,NULL) && !sqlite3_close(db));
    seal_raw("../odd.db",&odd);
    assert(put(&odd,odd.count,true,"twelve chars")==0 && people(5)==2);

    /* No room before, during and after the upload. */
    full=true;
    assert(put(&good,good.count,true,"twelve chars")==DB_ERROR && people(5)==2);
    full=false;
    nostage=true;
    assert(put(&good,good.count,true,"twelve chars")==0 && people(5)==2);
    nostage=false;
    struct rlimit limit,small;
    assert(!getrlimit(RLIMIT_FSIZE,&limit) && signal(SIGXFSZ,SIG_IGN)!=SIG_ERR);
    small=limit;
    small.rlim_cur=6000;
    assert(!setrlimit(RLIMIT_FSIZE,&small));
    assert(put(&good,good.count,true,"twelve chars")==DB_ERROR);
    assert(!setrlimit(RLIMIT_FSIZE,&limit) && people(5)==2);
    /* A damaged stored copy never leaves as a file. */
    int fd=open("backup-1/ledger.db",O_WRONLY);
    unsigned char junk[4096];
    memset(junk,0xa5,sizeof junk);
    assert(fd>=0 && pwrite(fd,junk,sizeof junk,4096)==(ssize_t)sizeof junk && !close(fd));
    assert(archive_export(&a,1,PASS,12)==BAD_INPUT && !a.open);
    assert(!system("rm -r backup-1"));

    /* Restore the imported copy through the normal path, then return. */
    assert(put(&good,good.count,true,"twelve chars")==1);
    assert(backup_restore(&live,LIVE,5)==OK && !live);
    live=load(LIVE);
    assert(people(4)==3 && people(5)==1);
    assert(backup_restore(&live,LIVE,4)==OK);
    live=load(LIVE);
    assert(put(&other,other.count,true,"twelve chars")==1 && people(5)==2);
    assert(!sqlite3_close(live) && !chdir(".."));

    int total=0,before=0,after=0;
    for (int stop=1,finished=0;!finished;stop++) {
        assert(stop<120 && !system("rm -rf case && cp -a base case") && !chdir("case"));
        pid_t pid=fork();
        if (!pid) {
            live=load(LIVE);
            countdown=stop;
            _exit(put(&good,good.count,true,"twelve chars")==1 ? 0 : 1);
        }
        int status;
        assert(waitpid(pid,&status,0)==pid && WIFEXITED(status));
        finished=!WEXITSTATUS(status);
        assert(finished || WEXITSTATUS(status)==9);
        pid=fork();
        if (!pid) { countdown=1+stop%4; backups_settle(); _exit(0); }
        assert(waitpid(pid,&status,0)==pid && WIFEXITED(status));
        assert(backups_settle() && gone());
        int now=people(5);
        assert(now==1 || now==2);
        if (now==1) after++; else before++;
        assert(people(2)==1 && people(4)==1 && !chdir(".."));
        total++;
    }
    assert(before>4 && after>4);
    printf("PASS encrypted backup files: tampering, storage limits and %d interruption points\n",total);
    return 0;
}
