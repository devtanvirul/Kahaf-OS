/* Test-only guard survives worker exit. No real network operations. */
#define _POSIX_C_SOURCE 200809L
#include "../../policy/mode_service.h"
#include "../../native/credentials.h"
#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>

static bool hold(void *ctx)
{
    (void)ctx;
    int fd=open("held",O_CREAT|O_WRONLY|O_NOFOLLOW,0600);
    return fd>=0 && !close(fd);
}

static bool install(void *ctx,enum PolicyMode mode)
{
    (void)ctx;
    assert(!access("held",F_OK));
#ifdef MODE_GUEST_EVIDENCE
    /* Negative preflight only. A socket path is never proof of authority.
     * Full challenge validation remains mandatory at release. */
    struct stat feed;
    if (lstat("/tmp/mode-feed.sock",&feed) || !S_ISSOCK(feed.st_mode) || feed.st_uid!=0)
        return false;
#endif
    if (!access("interrupt",F_OK)) _exit(39);
    if (!unlink("fail-once")) return false;
    assert(errno==ENOENT);
    if (!unlink("expose-on-install")) assert(!chmod("policy-mode.db",0644));
    FILE *f=fopen("installed","w");
    return f && fprintf(f,"%d",mode)==1 && !fclose(f);
}

static bool release(void *ctx)
{
    (void)ctx;
#ifdef MODE_GUEST_EVIDENCE
    extern bool mode_evidence(void);
    if (!mode_evidence()) return false;
#endif
    return !unlink("held");
}

int main(int argc,char **argv)
{
    assert(argc==3 && geteuid() && getegid());
    if (!strcmp(argv[2],"init")) {
        int dir=state_lock(argv[1]);
        sqlite3 *db=NULL;
        assert(dir>=0 && provision(dir,"init") && !close(dir));
        assert(mode_open(true,&db)==OK && !sqlite3_close(db));
        return 0;
    }
    ModeDriver d={NULL,hold,install,release};
    return mode_serve(argv[1],argv[2],&d) ? 0 : 1;
}
