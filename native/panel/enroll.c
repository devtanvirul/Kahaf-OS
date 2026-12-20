#define _GNU_SOURCE
#include "enroll.h"
#include <errno.h>
#include <fcntl.h>
#include <openssl/crypto.h>
#include <stdio.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#ifndef HOME_DIR
#define HOME_DIR "/etc/kahaf"
#endif
#ifndef ADMIN
#define ADMIN "/usr/libexec/kahaf/admin"
#endif
_Static_assert(ATOMIC_INT_LOCK_FREE==2,"shared attempts require lock-free int");

static int owned(const char *path,int directory)
{
    struct stat st;
    return !lstat(path,&st) && st.st_uid==geteuid() && !(st.st_mode&0077) &&
        (directory ? S_ISDIR(st.st_mode) : S_ISREG(st.st_mode) && st.st_nlink==1);
}

static int absent(const char *path)
{
    struct stat st;
    return lstat(path,&st)<0 && errno==ENOENT;
}

int enrollment_open(Enrollment *g,const char *mode)
{
    struct timespec now;
    struct stat st;
    char code[33]={0};
    if (!geteuid() || !getegid() || !owned(HOME_DIR,1)) return 0;
    g->recovery=!strcmp(mode,"recover");
    if (g->recovery) {
        if (!owned(HOME_DIR "/state",1) || !owned(HOME_DIR "/state/billing.db",0) ||
            !owned(HOME_DIR "/state/admin.verifier",0)) return 0;
    } else if (strcmp(mode,"setup") || !absent(HOME_DIR "/state") ||
               !absent(HOME_DIR "/billing.db") || !absent(HOME_DIR "/admin.verifier")) return 0;

    /* The private launcher supplies 128 fresh random bits as 32 lowercase
     * hexadecimal characters. Never take a code from argv, a URL or a log. */
    if (fstat(0,&st) || !S_ISFIFO(st.st_mode) ||
        fread(code,1,sizeof code,stdin)!=32 || ferror(stdin) || !feof(stdin) ||
        strspn(code,"0123456789abcdef")!=32 || clock_gettime(CLOCK_MONOTONIC,&now)) return 0;
    memcpy(g->code,code,32);
    OPENSSL_cleanse(code,sizeof code);
    g->deadline=now.tv_sec+300;
    atomic_init(&g->remaining,5);
    return 1;
}

int enrollment_status(Enrollment *g)
{
    struct timespec now;
    int left=atomic_load(&g->remaining);
    if (left>0 && (clock_gettime(CLOCK_MONOTONIC,&now) || now.tv_sec>=g->deadline)) {
        while (left>0 && !atomic_compare_exchange_weak(&g->remaining,&left,ABORTED)) {}
        return atomic_load(&g->remaining);
    }
    return left;
}

static int commit_password(int recovery,const char *password,size_t len)
{
    int input[2];
    if (pipe2(input,O_CLOEXEC)) return 0;
    /* A single write below PIPE_BUF, with both ends still held. */
    int ready=write(input[1],password,len)==(ssize_t)len;
    close(input[1]);
    pid_t parent=getpid();
    pid_t child=ready ? fork() : -1;
    if (!child) {
        if (prctl(PR_SET_PDEATHSIG,SIGKILL,0,0,0) || getppid()!=parent ||
            dup2(input[0],STDIN_FILENO)<0) _exit(1);
        close(input[0]);
        execl(ADMIN,"admin",recovery?"browser-recover":"bootstrap",
              recovery?HOME_DIR "/state":HOME_DIR,(char *)NULL);
        _exit(1);
    }
    close(input[0]);
    if (child<0) return 0;
    int status;
    while (waitpid(child,&status,0)<0) if (errno!=EINTR) return 0;
    return WIFEXITED(status) && WEXITSTATUS(status)==0;
}

int enrollment_submit(Enrollment *g,const char *code,char *password,size_t len)
{
    if (len<12 || len>256 || memchr(password,0,len)) return 400;
    int valid=strlen(code)==32 && !CRYPTO_memcmp(code,g->code,32);
    /* Every request child shares one deadline and attempt counter. Claim
     * before touching storage. A failed write also consumes the grant. */
    for (;;) {
        int left=enrollment_status(g);
        if (left<=0) return 410;
        int next=valid ? CLAIMED : left==1 ? ABORTED : left-1;
        if (!atomic_compare_exchange_strong(&g->remaining,&left,next)) continue;
        if (!valid) return next==ABORTED ? 410 : 403;
        int ok=commit_password(g->recovery,password,len);
        OPENSSL_cleanse(password,len);
        atomic_store(&g->remaining,ok?COMPLETE:ABORTED);
        return ok?201:409;
    }
}
