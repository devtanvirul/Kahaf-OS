#define _GNU_SOURCE
#include "../../policy/mode_control.h"
#include "../../native/credentials.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* No network device. Stop the whole VM at a real SQLite boundary. */
typedef struct {
    sqlite3 *db;
    bool held,cut_install,cut_release;
    enum PolicyMode selected;
} Disk;

static void cut(const char *marker)
{
    sync();
    puts(marker);
    fflush(stdout);
    for (;;) pause();
}

static bool hold(void *ctx)
{
    Disk *d=ctx;
    assert(!d->held);
    d->held=true;
    return true;
}

static bool install(void *ctx,enum PolicyMode mode)
{
    Disk *d=ctx;
    assert(d->held);
    d->selected=mode;
    if (d->cut_install) {
        assert(mode==MODE_OPENWRT && !sqlite3_get_autocommit(d->db));
        assert(!sqlite3_db_cacheflush(d->db));
        struct stat st;
        assert(!stat("policy-mode.db-journal",&st) && st.st_size>512);
        cut("CUT_MODE_INSTALL");
    }
    return true;
}

static bool release(void *ctx)
{
    Disk *d=ctx;
    assert(d->held && sqlite3_get_autocommit(d->db));
    if (d->cut_release) {
        assert(d->selected==MODE_OPENWRT);
        cut("CUT_MODE_COMMITTED");
    }
    d->held=false;
    return true;
}

int main(int argc,char **argv)
{
    assert(argc==2);
    bool first=!strcmp(argv[1],"install"), second=!strcmp(argv[1],"commit");
    assert(first || second || !strcmp(argv[1],"verify"));
    if (first) assert(!mkdir("mode-state",0700));
    int dir=state_lock("mode-state");
    assert(dir>=0);
    /* Only this isolated disk uses the public fixture passphrase. */
    const char password[]="offline disk fixture";
    if (first) {
        int fds[2];
        assert(!pipe(fds));
        assert(write(fds[1],password,sizeof password-1)==(ssize_t)sizeof password-1);
        assert(!close(fds[1]) && dup2(fds[0],STDIN_FILENO)==STDIN_FILENO);
        assert(!close(fds[0]) && provision(dir,"init"));
    }
    assert(!close(dir));
    Disk d={0};
    ModeDriver driver={&d,hold,install,release};
    assert(mode_open(first,&d.db)==OK);
    assert(mode_recover(d.db,&driver)==OK && !d.held);
    assert(d.selected==((first || second) ? MODE_KAHAF : MODE_OPENWRT));
    assert(access("policy-mode.db-journal",F_OK)!=0);
    Admin admin={0};
    Verifier v;
    Ticket ticket={0};
    ModeState state;
    assert(mode_read(d.db,&admin,&ticket,1,&state)==FORBIDDEN);
    assert(load_verifier(&v) && admin_login(&admin,&v,password,2,&ticket)==OK);
    assert(mode_read(d.db,&admin,&ticket,3,&state)==OK && state.mode==d.selected);
    if (first || second) {
        assert(state.revision==0);
        d.cut_install=first;
        d.cut_release=second;
        mode_change(d.db,&admin,&ticket,4,0,MODE_OPENWRT,&driver);
        return 1;
    }
    assert(state.revision==1);
    assert(mode_change(d.db,&admin,&ticket,4,0,MODE_KAHAF,&driver)==STALE);
    assert(mode_change(d.db,&admin,&ticket,5,1,MODE_KAHAF,&driver)==OK);
    assert(!sqlite3_close(d.db) && mode_open(false,&d.db)==OK);
    assert(mode_recover(d.db,&driver)==OK && !d.held && d.selected==MODE_KAHAF);
    assert(mode_read(d.db,&admin,&ticket,6,&state)==OK && state.revision==2);
    assert(!sqlite3_close(d.db));
    puts("PASS mode disk rollback, committed selection, stale rejection and guarded return");
}
