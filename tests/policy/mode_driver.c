#define _POSIX_C_SOURCE 200809L
/* Test-only synchronous driver. The parent verifies each step in its
 * disposable namespace. Never interpret peer data as a command. */
#include "../../policy/mode_service.h"
#include "../../native/credentials.h"
#include <openssl/crypto.h>
#include <string.h>
#include <time.h>
#include <assert.h>
#include <stdio.h>
#include <unistd.h>

static bool step(const char *name)
{
    assert(puts(name)>=0 && !fflush(stdout));
    int rc=getchar();
    assert((rc=='0' || rc=='1') && getchar()=='\n');
    return rc=='1';
}

static bool hold(void *ctx) { (void)ctx; return step("hold"); }
static bool release(void *ctx) { (void)ctx; return step("release"); }
static bool install(void *ctx,enum PolicyMode mode)
{
    (void)ctx;
    return step(mode==MODE_KAHAF ? "kahaf" : "open");
}

static int64_t now(void)
{
    struct timespec ts;
    assert(!clock_gettime(CLOCK_MONOTONIC,&ts));
    return ts.tv_sec;
}

int main(int argc,char **argv)
{
    if (argc==4 && !strcmp(argv[2],"serve")) {
        ModeDriver driver={NULL,hold,install,release};
        return mode_serve(argv[1],argv[3],&driver) ? 0 : 1;
    }
    bool recovery=argc==3 && !strcmp(argv[2],"recover");
    assert((argc==2 || recovery) && geteuid()!=0 && state_lock(argv[1])>=0);
    Admin admin={0};
    Ticket ticket;
    Verifier verifier;
    char password[65];
    assert(fgets(password,sizeof password,stdin) && strlen(password)==49 && password[48]=='\n');
    password[48]=0;
    assert(load_verifier(&verifier));
    assert(admin_login(&admin,&verifier,password,now(),&ticket)==OK);
    OPENSSL_cleanse(password,sizeof password);
    OPENSSL_cleanse(&verifier,sizeof verifier);
    ModeDriver d={NULL,hold,install,release};
    sqlite3 *db=NULL;
    if (recovery) {
        ModeState state;
        assert(mode_open(false,&db)==OK);
        assert(mode_read(db,&admin,&ticket,now(),&state)==OK &&
               state.revision==2 && state.mode==MODE_KAHAF);
        /* An incomplete binding set must not reach release. */
        assert(mode_recover(db,&d)==MODE_RECOVERY_REQUIRED);
        assert(mode_recover(db,&d)==OK);
        assert(mode_read(db,&admin,&ticket,now(),&state)==OK &&
               state.revision==2 && state.mode==MODE_KAHAF);
        assert(!sqlite3_close(db));
        return 0;
    }
    assert(mode_open(true,&db)==OK);
    assert(mode_change(db,&admin,&ticket,now(),0,MODE_OPENWRT,&d)==OK);
    assert(mode_change(db,&admin,&ticket,now(),1,MODE_KAHAF,&d)==MODE_ROLLED_BACK);
    assert(!sqlite3_close(db) && mode_open(false,&db)==OK);
    ModeState state;
    assert(mode_read(db,&admin,&ticket,now(),&state)==OK && state.revision==1 && state.mode==MODE_OPENWRT);
    assert(mode_change(db,&admin,&ticket,now(),1,MODE_KAHAF,&d)==OK);
    assert(!sqlite3_close(db) && mode_open(false,&db)==OK);
    assert(mode_read(db,&admin,&ticket,now(),&state)==OK && state.revision==2 && state.mode==MODE_KAHAF);
    /* The parent terminates this process during guarded reconciliation. */
    mode_recover(db,&d);
    return 1;
}
