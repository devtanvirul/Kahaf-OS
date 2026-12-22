#define _GNU_SOURCE
/* kahaf control STATE
 *
 * The only way from the panel to the router configuration. It runs as root
 * because it writes /etc/config/kahaf, so it does as little as possible: it
 * turns three named options on or off and reloads the one service that
 * belongs to the option. It has no network socket and accepts only the
 * account that owns STATE. It cannot touch another option, file or service. */
#include "control.h"
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#ifndef UCI
#define UCI "/sbin/uci"
#endif
#ifndef INIT_DIR
#define INIT_DIR "/etc/init.d"
#endif
#define KEY "kahaf.main."
enum { SECONDS=20 };

static const char *const names[CONTROL_OPTIONS]={"traffic","portal","policy"};
static volatile sig_atomic_t stopped;
static void stop(int s) { (void)s; stopped=1; }

/* Fixed program, no shell, no inherited environment, bounded time and output. */
static bool run(char *const args[],char *out,size_t size)
{
    int result[2];
    if (pipe2(result,O_CLOEXEC)) return false;
    pid_t pid=fork();
    if (!pid) {
        char *const env[]={"PATH=/usr/sbin:/usr/bin:/sbin:/bin",NULL};
        int null=open("/dev/null",O_RDWR|O_CLOEXEC);
        if (null<0 || dup2(null,0)<0 || dup2(result[1],1)<0 || dup2(null,2)<0 || setpgid(0,0)) _exit(126);
        signal(SIGPIPE,SIG_DFL);
        execve(args[0],args,env);
        _exit(127);
    }
    close(result[1]);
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
        if (done<0 || now.tv_sec-start.tv_sec>=SECONDS) ok=false;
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

/* Empty when the option is missing. */
static void get(const char *option,char out[64])
{
    char key[48];
    snprintf(key,sizeof key,KEY "%s",option);
    char *const args[]={UCI,"-q","get",key,NULL};
    if (!run(args,out,64)) out[0]=0;
}

/* The words that config_get_bool accepts. */
static bool enabled(const char *option)
{
    char v[64];
    get(option,v);
    return !strcmp(v,"1") || !strcmp(v,"on") || !strcmp(v,"true") || !strcmp(v,"yes") || !strcmp(v,"enabled");
}

static bool usable(int option)
{
    char customer[64],management[64],address[64];
    get("customer",customer);
    get("management",management);
    if (!customer[0] || !management[0] || !strcmp(customer,management) || !strcmp(customer,"lo")) return false;
    if (option!=CONTROL_PORTAL) return true;
    get("customer_address",address);
    return address[0]!=0;
}

static void state(unsigned char out[CONTROL_REPLY])
{
    char changes[64];
    char *const args[]={UCI,"-q","changes","kahaf",NULL};
    out[2]=out[3]=0;
    for (int i=0;i<CONTROL_OPTIONS;i++) {
        if (enabled(names[i])) out[2]|=(unsigned char)(1<<i);
        if (usable(i)) out[3]|=(unsigned char)(1<<i);
    }
    /* If this cannot be read, assume that somebody is editing. */
    out[4]=!run(args,changes,sizeof changes) || changes[0];
}

static enum ControlResult change(int option,bool on,bool seen)
{
    unsigned char now[CONTROL_REPLY];
    state(now);
    if (!!(now[2]&(1<<option))!=seen) return CONTROL_STALE;
    /* A commit would also save changes that somebody else has prepared. */
    if (now[4]) return CONTROL_WAITING;
    if (on && !(now[3]&(1<<option))) return CONTROL_NOT_READY;
    if (on==seen) return CONTROL_OK;
    char value[48],script[128];
    snprintf(value,sizeof value,KEY "%s=%d",names[option],on);
    snprintf(script,sizeof script,INIT_DIR "/kahaf-%s",names[option]);
    char *const set[]={UCI,"-q","set",value,NULL},*const commit[]={UCI,"-q","commit","kahaf",NULL};
    char *const undo[]={UCI,"-q","revert","kahaf",NULL},*const reload[]={script,"reload",NULL};
    if (!run(set,NULL,0) || !run(commit,NULL,0)) {
        run(undo,NULL,0);
        return CONTROL_FAILED;
    }
    /* Without its reload the saved value counts only after a restart. */
    return run(reload,NULL,0) && enabled(names[option])==on ? CONTROL_OK : CONTROL_FAILED;
}

static void serve(int fd,uid_t uid)
{
    struct ucred peer;
    socklen_t size=sizeof peer;
    struct timeval limit={.tv_sec=2};
    unsigned char in[8],out[CONTROL_REPLY]={0};
    if (getsockopt(fd,SOL_SOCKET,SO_PEERCRED,&peer,&size) || peer.uid!=uid ||
        setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&limit,sizeof limit)) return;
    ssize_t n=recv(fd,in,sizeof in,0);
    if (n==4 && in[0]==CONTROL_SET && in[1]<CONTROL_OPTIONS && in[2]<2 && in[3]<2) {
        out[1]=(unsigned char)change(in[1],in[2],in[3]);
        fprintf(stderr,"kahaf-control: %s %s: result %u\n",names[in[1]],in[2] ? "on" : "off",out[1]);
    } else if (n!=1 || in[0]!=CONTROL_READ) out[1]=CONTROL_REFUSED;
    if (out[1]!=CONTROL_REFUSED) state(out);
    (void)!send(fd,out,sizeof out,MSG_NOSIGNAL);
}

int main(int argc,char **argv)
{
    struct stat st;
    if (argc!=2 || argv[1][0]!='/' || geteuid() || lstat(argv[1],&st) || !S_ISDIR(st.st_mode) ||
        (st.st_mode&0077) || !st.st_uid || !st.st_gid || chdir("/")) {
        fprintf(stderr,"kahaf-control: needs root and private state\n");
        return 1;
    }
    umask(0077);
    struct stat dir;
    struct sockaddr_un addr={.sun_family=AF_UNIX,.sun_path=CONTROL_SOCKET};
    if ((mkdir(CONTROL_DIR,0700) && errno!=EEXIST) || lstat(CONTROL_DIR,&dir) || !S_ISDIR(dir.st_mode) ||
        dir.st_uid || chown(CONTROL_DIR,0,st.st_gid) || chmod(CONTROL_DIR,0710)) return 1;
    int fd=socket(AF_UNIX,SOCK_SEQPACKET|SOCK_CLOEXEC,0);
    /* A second helper finds the first one answering and leaves. */
    if (fd<0 || !connect(fd,(struct sockaddr *)&addr,sizeof addr)) return 1;
    close(fd);
    unlink(CONTROL_SOCKET);
    fd=socket(AF_UNIX,SOCK_SEQPACKET|SOCK_CLOEXEC,0);
    if (fd<0 || bind(fd,(struct sockaddr *)&addr,sizeof addr) || chown(CONTROL_SOCKET,0,st.st_gid) ||
        chmod(CONTROL_SOCKET,0660) || listen(fd,4)) return 1;
    struct sigaction end={.sa_handler=stop};
    signal(SIGPIPE,SIG_IGN);
    sigaction(SIGTERM,&end,NULL);
    sigaction(SIGINT,&end,NULL);
    prctl(PR_SET_NO_NEW_PRIVS,1,0,0,0);
    while (!stopped) {
        int peer=accept4(fd,NULL,NULL,SOCK_CLOEXEC);
        if (peer<0) { if (errno==EINTR || errno==ECONNABORTED) continue; break; }
        serve(peer,st.st_uid);
        close(peer);
    }
    unlink(CONTROL_SOCKET);
    return stopped ? 0 : 1;
}
