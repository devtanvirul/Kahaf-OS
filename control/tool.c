#define _GNU_SOURCE
#include "tool.h"
#include <fcntl.h>
#include <glob.h>
#include <limits.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

/* rpcd keeps the edits of every LuCI session in a directory of its own, where
 * the uci program does not look. It removes them with the session. */
#ifndef SESSION_EDITS
#define SESSION_EDITS "/var/run/rpcd/uci-"
#endif

enum { SECONDS=20 };

bool run(char *const args[],const char *in,char *out,size_t size) { return run_for(args,in,out,size,SECONDS); }

bool run_for(char *const args[],const char *in,char *out,size_t size,int seconds)
{
    int result[2],feed[2]={-1,-1};
    size_t length=in ? strlen(in) : 0;
    /* A pipe always takes PIPE_BUF bytes, so this cannot block. */
    if (length>PIPE_BUF || pipe2(result,O_CLOEXEC)) return false;
    if (in && (pipe2(feed,O_CLOEXEC) || write(feed[1],in,length)!=(ssize_t)length)) {
        for (int i=0;i<2;i++) { close(result[i]); if (feed[i]>=0) close(feed[i]); }
        return false;
    }
    pid_t pid=fork();
    if (!pid) {
        char *const env[]={"PATH=/usr/sbin:/usr/bin:/sbin:/bin",NULL};
        int null=open("/dev/null",O_RDWR|O_CLOEXEC);
        if (null<0 || dup2(in ? feed[0] : null,0)<0 || dup2(result[1],1)<0 || dup2(null,2)<0 || setpgid(0,0)) _exit(126);
        signal(SIGPIPE,SIG_DFL);
        sigset_t none;
        sigemptyset(&none);
        sigprocmask(SIG_SETMASK,&none,NULL);
        execve(args[0],args,env);
        _exit(127);
    }
    close(result[1]);
    if (in) { close(feed[0]); close(feed[1]); }
    struct timespec start,now;
    clock_gettime(CLOCK_MONOTONIC,&start);
    size_t used=0;
    int status=1;
    pid_t done=0;
    bool ok=pid>0,open=true;
    while (ok && !done) {
        struct pollfd p={open ? result[0] : -1,POLLIN,0};
        if (poll(&p,1,20)>0) {
            char spare[256];
            ssize_t n=read(result[0],spare,sizeof spare);
            if (n<=0) open=false;
            else for (ssize_t i=0;i<n && out && used+1<size;i++) out[used++]=spare[i];
        }
        done=waitpid(pid,&status,WNOHANG);
        clock_gettime(CLOCK_MONOTONIC,&now);
        if (done<0 || now.tv_sec-start.tv_sec>=seconds) ok=false;
    }
    /* What a finished program wrote may still be in the pipe. */
    if (ok && out && open && !fcntl(result[0],F_SETFL,O_NONBLOCK)) {
        ssize_t n=read(result[0],out+used,size-1-used);
        if (n>0) used+=(size_t)n;
    }
    if (pid>0 && !done) { kill(-pid,SIGKILL); kill(pid,SIGKILL); waitpid(pid,&status,0); }
    close(result[0]);
    if (out) {
        while (used && out[used-1]=='\n') used--;
        out[used]=0;
    }
    return ok && WIFEXITED(status) && !WEXITSTATUS(status);
}

void get(const char *key,char out[64])
{
    char *const args[]={UCI,"-q","get",(char *)key,NULL};
    if (!run(args,NULL,out,64)) out[0]=0;
}

bool unsaved(const char *config)
{
    char changes[64],pattern[256];
    char *const args[]={UCI,"-q","changes",(char *)config,NULL};
    if (!run(args,NULL,changes,sizeof changes) || changes[0]) return true;
    glob_t found;
    struct stat st;
    int length=snprintf(pattern,sizeof pattern,SESSION_EDITS "*/%s",config);
    if (length<0 || (size_t)length>=sizeof pattern) return true;
    int result=glob(pattern,GLOB_NOSORT,NULL,&found);
    if (result) return result!=GLOB_NOMATCH;
    bool any=false;
    /* Applied and reverted edits leave an empty file or none. */
    for (size_t i=0;i<found.gl_pathc;i++) any=any || (!lstat(found.gl_pathv[i],&st) && st.st_size>0);
    globfree(&found);
    return any;
}
