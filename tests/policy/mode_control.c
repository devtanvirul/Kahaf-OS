#define _GNU_SOURCE
#include "../../policy/mode_control.h"
#include <assert.h>
#include <stdio.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

typedef struct {
    bool held,cut,fail_release;
    int failures,calls;
    enum PolicyMode active;
} Lab;

static bool hold(void *ctx)
{
    Lab *lab=ctx;
    lab->calls++;
    lab->held=true;
    return true;
}

static bool install(void *ctx,enum PolicyMode mode)
{
    Lab *lab=ctx;
    assert(lab->held);
    lab->active=mode;
    if (lab->cut) _exit(31);
    if (!lab->failures) return true;
    lab->failures--;
    return false;
}

static bool release(void *ctx)
{
    Lab *lab=ctx;
    assert(lab->held);
    if (lab->fail_release) return false;
    lab->held=false;
    return true;
}

static int veto(void *ctx)
{
    assert(((Lab *)ctx)->held);
    return 1;
}

int main(int argc,char **argv)
{
    assert(argc==2 && !mkdir(argv[1],0700) && !chdir(argv[1]));
    Lab *lab=mmap(NULL,sizeof *lab,PROT_READ|PROT_WRITE,MAP_SHARED|MAP_ANONYMOUS,-1,0);
    assert(lab!=MAP_FAILED);
    ModeDriver driver={lab,hold,install,release};
    sqlite3 *db=NULL,*other=NULL;
    assert(mode_open(false,&db)==DB_ERROR && mode_open(true,&db)==OK);
    assert(mode_open(true,&other)==DB_ERROR);
    assert(!chmod("policy-mode.db",0644) && mode_open(false,&other)==DB_ERROR);
    assert(!chmod("policy-mode.db",0600));
    assert(!link("policy-mode.db","alias") && mode_open(false,&other)==DB_ERROR);
    assert(!unlink("alias"));
    Admin a={0};
    Ticket t={0};
    Verifier v;
    ModeState state;
    const char *secret="disposable test passphrase";
    assert(admin_provision(secret,&v)==OK);
    assert(admin_login(&a,&v,"incorrect test password",1,&t)==FORBIDDEN);
    assert(mode_read(db,&a,&t,1,&state)==FORBIDDEN);
    assert(admin_login(&a,&v,secret,2,&t)==OK);
    Ticket bad=t;
    bad.csrf[0]^=1;
    assert(mode_change(db,&a,&bad,3,0,MODE_OPENWRT,&driver)==FORBIDDEN);
    bad=t;
    bad.session[0]^=1;
    assert(mode_change(db,&a,&bad,3,0,MODE_OPENWRT,&driver)==FORBIDDEN);
    assert(mode_change(db,&a,&t,3,0,99,&driver)==BAD_INPUT);
    assert(mode_change(db,&a,&t,3,0,MODE_KAHAF,&driver)==BAD_INPUT);
    assert(lab->calls==0);
    assert(mode_change(db,&a,&t,4,0,MODE_OPENWRT,&driver)==OK);
    assert(!lab->held && lab->active==MODE_OPENWRT);
    assert(mode_change(db,&a,&t,5,0,MODE_KAHAF,&driver)==STALE && lab->calls==1);
    assert(mode_open(false,&other)==OK && !sqlite3_exec(other,"BEGIN IMMEDIATE",NULL,NULL,NULL));
    assert(mode_change(db,&a,&t,5,1,MODE_KAHAF,&driver)==DB_ERROR && lab->calls==1);
    assert(!sqlite3_close(other));
    lab->failures=1;
    assert(mode_change(db,&a,&t,6,1,MODE_KAHAF,&driver)==MODE_ROLLED_BACK);
    assert(!lab->held && lab->active==MODE_OPENWRT);
    lab->failures=2;
    assert(mode_change(db,&a,&t,7,1,MODE_KAHAF,&driver)==MODE_RECOVERY_REQUIRED);
    assert(lab->held && !sqlite3_close(db) && mode_open(false,&db)==OK);
    assert(mode_recover(db,&driver)==OK && lab->active==MODE_OPENWRT);
    sqlite3_commit_hook(db,veto,lab);
    assert(mode_change(db,&a,&t,8,1,MODE_KAHAF,&driver)==MODE_RECOVERY_REQUIRED);
    assert(lab->held && !sqlite3_close(db) && mode_open(false,&db)==OK);
    assert(mode_recover(db,&driver)==OK && lab->active==MODE_OPENWRT);
    assert(!sqlite3_close(db));
    pid_t child=fork();
    assert(child>=0);
    if (!child) {
        lab->cut=true;
        assert(mode_open(false,&db)==OK);
        mode_change(db,&a,&t,9,1,MODE_KAHAF,&driver);
        _exit(1);
    }
    int status;
    assert(waitpid(child,&status,0)==child && WIFEXITED(status) && WEXITSTATUS(status)==31);
    assert(lab->held && lab->active==MODE_KAHAF);
    lab->cut=false;
    assert(mode_open(false,&db)==OK && mode_recover(db,&driver)==OK);
    assert(!lab->held && lab->active==MODE_OPENWRT);
    lab->fail_release=true;
    assert(mode_change(db,&a,&t,10,1,MODE_KAHAF,&driver)==MODE_RECOVERY_REQUIRED);
    assert(lab->held && !sqlite3_close(db) && mode_open(false,&db)==OK);
    lab->fail_release=false;
    assert(mode_recover(db,&driver)==OK && !lab->held && lab->active==MODE_KAHAF);
    assert(mode_read(db,&a,&t,11,&state)==OK && state.revision==2 && state.mode==MODE_KAHAF);
    assert(mode_change(db,&a,&t,3611,2,MODE_OPENWRT,&driver)==FORBIDDEN);
    assert(!sqlite3_exec(db,"PRAGMA user_version=2",NULL,NULL,NULL));
    assert(mode_recover(db,&driver)==MODE_RECOVERY_REQUIRED && lab->held);
    assert(!sqlite3_close(db) && mode_open(false,&db)==DB_ERROR);
    assert(!munmap(lab,sizeof *lab));
    puts("PASS authenticated mode CAS, rollback, guard retention, interrupted install and committed recovery");
}
