/* Stop the process at every rename and removal made by a backup or restore.
 * Each case starts from the same three full slots and an older undo copy. */
#define _GNU_SOURCE
#include "../backend/registry.h"
#include "../policy/backups.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#define LIVE "billing.db"
static int countdown=-1;
static void step(void) { if (countdown>0 && !--countdown) _exit(9); }
int __real_renameat2(int,const char *,int,const char *,unsigned);
int __real_rename(const char *,const char *);
int __real_unlink(const char *);
int __real_rmdir(const char *);
int __wrap_renameat2(int a,const char *x,int b,const char *y,unsigned f) { step(); return __real_renameat2(a,x,b,y,f); }
int __wrap_rename(const char *x,const char *y) { step(); return __real_rename(x,y); }
int __wrap_unlink(const char *x) { step(); return __real_unlink(x); }
int __wrap_rmdir(const char *x) { step(); return __real_rmdir(x); }

static sqlite3 *load(const char *path)
{
    sqlite3 *db=NULL;
    assert(store_open(path,false,&db)==OK);
    return db;
}

/* The number of customers identifies a generation. 0 means no copy. */
static int people(const char *path)
{
    if (access(path,F_OK)) return 0;
    sqlite3 *db=load(path);
    sqlite3_stmt *s=NULL;
    assert(!sqlite3_prepare_v2(db,"SELECT count(*) FROM customer",-1,&s,NULL));
    assert(sqlite3_step(s)==SQLITE_ROW);
    int n=sqlite3_column_int(s,0);
    sqlite3_finalize(s);
    assert(!sqlite3_close(db));
    return n;
}

static int slot(int i)
{
    char path[64];
    return backup_path(i,path) ? people(path) : 0;
}

static void enroll(sqlite3 *db,int id)
{
    ChangeSet c={.change=ENROLL,.customer=id,.request=1,.day=20260101,.name="Test",
        .phone="",.cap=2,.plan={.fee=500,.end=20260131,.anchor=31,.grace=5}};
    assert(registry_change(db,&c)==OK);
}

static int run(int op,int which)
{
    sqlite3 *db=load(LIVE);
    int rc=op ? backup_restore(&db,LIVE,which) : backup_create(db,LIVE);
    if (db) assert(!sqlite3_close(db));
    return rc;
}

static int daily(void)
{
    sqlite3 *db=load(LIVE);
    int rc=backup_daily(db,LIVE);
    assert(!sqlite3_close(db));
    return rc;
}

static void clean(void)
{
    const char *gone[]={"backup-new","daily-new","restore-next","restore-prior","billing.db-journal"};
    for (size_t i=0;i<5;i++) assert(access(gone[i],F_OK));
    assert(system("test -z \"$(ls -d .stage-* 2>/dev/null)\"")==0);
}

int main(int argc,char **argv)
{
    assert(argc==2 && !chdir(argv[1]));
    umask(0077);
    assert(!mkdir("base",0700) && !chdir("base"));
    sqlite3 *db=NULL;
    assert(store_open(LIVE,true,&db)==OK && registry_upgrade(db)==OK);
    BackupInfo info[BACKUP_COUNT];
    backups_list(info);
    assert(!info[0].saved && !info[3].saved);
    assert(!sqlite3_close(db));
    assert(run(1,1)==BAD_INPUT && run(1,0)==BAD_INPUT && run(1,5)==BAD_INPUT);
    for (int i=1;i<=5;i++) {
        db=load(LIVE);
        enroll(db,i);
        assert(!sqlite3_close(db));
        if (i<5) assert(run(0,0)==OK);
    }
    /* Four backups were made. The oldest is gone, the rest are in order. */
    assert(slot(1)==4 && slot(2)==3 && slot(3)==2 && !slot(4));
    assert(run(1,3)==OK && people(LIVE)==2 && slot(4)==5);
    assert(run(1,4)==OK && people(LIVE)==5 && slot(4)==2);
    assert(slot(1)==4 && slot(2)==3 && slot(3)==2);
    backups_list(info);
    for (int i=0;i<BACKUP_UNDO;i++) assert(info[i].saved>0 && info[i].bytes>0);
    /* The daily copy has two places of its own and moves no other one. */
    assert(!slot(6) && daily()==OK && slot(6)==5 && !slot(7));
    db=load(LIVE);
    enroll(db,6);
    assert(!sqlite3_close(db) && daily()==OK && slot(6)==6 && slot(7)==5);
    assert(slot(1)==4 && slot(2)==3 && slot(3)==2 && slot(4)==2);
    /* A stop after the copy was complete: the next start puts it in its place. */
    assert(!rename("daily-1","daily-new") && backups_settle() && slot(6)==6 && slot(7)==5);
    assert(run(1,7)==OK && people(LIVE)==5 && run(1,4)==OK && people(LIVE)==6 && run(1,7)==OK);
    assert(backup_delete(6,0)==BAD_INPUT && system("rm -rf daily-1 daily-2 before-restore && cp -a backup-3 before-restore")==0);
    clean();
    assert(!chdir(".."));

    int total=0;
    for (int op=0;op<3;op++) {
        int which=op==1 ? 2 : 4, finished=0, before=0, after=0;
        for (int stop=1;!finished;stop++) {
            assert(stop<60);
            assert(system("rm -rf case && cp -a base case")==0 && !chdir("case"));
            pid_t pid=fork();
            if (!pid) { countdown=stop; _exit(run(op,which)==OK ? 0 : 1); }
            int status;
            assert(waitpid(pid,&status,0)==pid && WIFEXITED(status));
            finished=!WEXITSTATUS(status);
            assert(finished || WEXITSTATUS(status)==9);
            /* Also stop the recovery itself once before letting it finish. */
            pid=fork();
            if (!pid) { countdown=1+stop%4; backups_settle(); _exit(0); }
            assert(waitpid(pid,&status,0)==pid && WIFEXITED(status));
            assert(backups_settle());
            clean();
            int live=people(LIVE),undo=slot(4);
            if (!op) {
                assert(live==5 && undo==2);
                bool made=slot(1)==5 && slot(2)==4 && slot(3)==3;
                assert(made || (slot(1)==4 && slot(2)==3 && slot(3)==2));
                if (made) after++; else before++;
            } else {
                bool swapped=live==(op==1 ? 3 : 2);
                assert(swapped ? undo==5 : (live==5 && undo==2));
                assert(slot(1)==4 && slot(2)==3 && slot(3)==2);
                if (swapped) after++; else before++;
            }
            assert(!chdir(".."));
            total++;
        }
        assert(before && after>1);
    }
    /* Delete each kind of slot. The others stay, also after a stop. */
    for (int which=1;which<=4;which++) {
        for (int stop=1,finished=0;!finished;stop++) {
            assert(stop<20);
            assert(system("rm -rf case && cp -a base case")==0 && !chdir("case"));
            backups_list(info);
            int64_t saved=info[which-1].saved;
            assert(backup_delete(which,saved+1)==BAD_INPUT && slot(which));
            pid_t pid=fork();
            if (!pid) { countdown=stop; _exit(backup_delete(which,saved)==OK ? 0 : 1); }
            int status;
            assert(waitpid(pid,&status,0)==pid && WIFEXITED(status));
            finished=!WEXITSTATUS(status);
            assert(finished || WEXITSTATUS(status)==9);
            assert(backups_settle());
            clean();
            const int whole[]={4,3,2,2};
            assert(people(LIVE)==5);
            for (int i=1;i<=4;i++) {
                /* rotate() may close no gap: a deletion never renames a copy. */
                int left=slot(i);
                assert(left==whole[i-1] || (i==which && !left));
                assert(left || access(i==4 ? "before-restore" : i==1 ? "backup-1" : i==2 ? "backup-2" : "backup-3",F_OK));
            }
            if (finished) {
                assert(!slot(which) && backup_delete(which,saved)==BAD_INPUT);
                /* The next backup uses the gap and drops nothing. */
                assert(run(0,0)==OK && slot(1)==5);
                if (which<4) assert(slot(2)==(which==1 ? 3 : 4) && slot(3)==(which==3 ? 3 : 2));
            }
            assert(!chdir(".."));
            total++;
        }
    }
    assert(backup_delete(0,1)==BAD_INPUT && backup_delete(6,1)==BAD_INPUT);
    /* A foreign file blocks removal. Never delete what we did not create. */
    assert(!chdir("case") && !mkdir("restore-next",0700));
    FILE *f=fopen("restore-next/unknown","w");
    assert(f && !fclose(f));
    assert(run(0,0)==DB_ERROR && !access("restore-next/unknown",F_OK));
    int kept=people(LIVE);
    assert(run(1,1)==DB_ERROR && people(LIVE)==kept);
    printf("PASS rotating backups and restore across %d interruption points\n",total);
    return 0;
}
