#define _GNU_SOURCE
/* kahaf traffic INTERFACE STATE RUNTIME
 *
 * Started as root by procd. It splits at once:
 * parent  user nobody with CAP_NET_ADMIN only. Runs nft with fixed arguments
 *         and text it generates itself. Never opens a database.
 * child   the owner of the state directory with no capability. Reads
 *         billing.db, writes usage.db and sends keys and MAC bytes only. */
#include "recorder.h"
#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <linux/capability.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/prctl.h>
#include <sys/signalfd.h>
#include <sys/socket.h>
#include <sys/syscall.h>
#include <sys/timex.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#ifndef LOCK
#define LOCK "/var/run/kahaf-traffic.lock"
#endif
enum { NOBODY=65534, REPLY_MS=60000, IDLE_MS=2000, BEAT=30 };
static const char halt[4]="STOP";

/* Drop to one user, and keep either CAP_NET_ADMIN or nothing. */
static bool restrict_to(uid_t uid,gid_t gid,bool network)
{
    for (int cap=0;cap<64;cap++) {
        if (network && cap==CAP_NET_ADMIN) continue;
        if (prctl(PR_CAPBSET_DROP,cap,0,0,0) && errno!=EINVAL) return false;
    }
    struct __user_cap_header_struct head={_LINUX_CAPABILITY_VERSION_3,0};
    struct __user_cap_data_struct data[2]={{0,0,0},{0,0,0}};
    if (network) data[0].effective=data[0].permitted=data[0].inheritable=1U<<CAP_NET_ADMIN;
    return !prctl(PR_SET_KEEPCAPS,network,0,0,0) && !setgroups(0,NULL) &&
        !setresgid(gid,gid,gid) && !setresuid(uid,uid,uid) && !syscall(SYS_capset,&head,data) &&
        (!network || !prctl(PR_CAP_AMBIENT,PR_CAP_AMBIENT_RAISE,CAP_NET_ADMIN,0,0)) &&
        !prctl(PR_SET_NO_NEW_PRIVS,1,0,0,0) && geteuid()==uid && getegid()==gid && setuid(0);
}

typedef struct { int fd; bool stop,failed; MeterRequest request; MeterReply reply; } Link;

/* Handles the stop notice, which may arrive while waiting for a reply. */
static ssize_t receive(Link *l,int ms)
{
    struct pollfd p={l->fd,POLLIN,0};
    int rc=poll(&p,1,ms);
    if (rc<=0) return rc<0 && errno!=EINTR ? -1 : 0;
    ssize_t n=recv(l->fd,&l->reply,sizeof l->reply,0);
    if (n<=0) { l->failed=true; return -1; }
    if (n==(ssize_t)sizeof halt && !memcmp(&l->reply,halt,sizeof halt)) { l->stop=true; return 0; }
    return n;
}

static enum MeterResult ask(Link *l,uint32_t op,const Station *rows,size_t count)
{
    l->request.op=op;
    l->request.count=(uint32_t)count;
    if (count) memcpy(l->request.rows,rows,count*sizeof *rows);
    size_t size=offsetof(MeterRequest,rows)+count*sizeof *rows;
    if (l->failed || send(l->fd,&l->request,size,MSG_NOSIGNAL)!=(ssize_t)size) {
        l->failed=true;
        return METER_FAILED;
    }
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC,&now);
    time_t limit=now.tv_sec+REPLY_MS/1000;
    ssize_t n=0;
    while (!n && now.tv_sec<limit) {
        n=receive(l,1000);
        clock_gettime(CLOCK_MONOTONIC,&now);
    }
    size=offsetof(MeterReply,rows);
    if (n<(ssize_t)size || l->reply.result>METER_FAILED || l->reply.count>METER_MAX ||
        (size_t)n!=size+l->reply.count*sizeof *l->reply.rows) {
        l->failed=true;
        return METER_FAILED;
    }
    return l->reply.result;
}

static enum MeterResult set(void *context,bool reset,const Station *rows,size_t count)
{
    return ask(context,reset ? METER_RESET : METER_SET,rows,count);
}

static enum MeterResult take(void *context,Reading *rows,size_t *count)
{
    Link *l=context;
    enum MeterResult rc=ask(l,METER_READ,NULL,0);
    *count=rc ? 0 : l->reply.count;
    memcpy(rows,l->reply.rows,*count*sizeof *rows);
    return rc;
}

static bool clocks(void *context,int64_t *wall,int64_t *boot,bool *synced)
{
    (void)context;
    struct timespec now,up;
    struct timex state={0};
    int rc=adjtimex(&state);
    *synced=rc>=0 && rc!=TIME_ERROR && !(state.status&STA_UNSYNC);
    if (clock_gettime(CLOCK_REALTIME,&now) || clock_gettime(CLOCK_BOOTTIME,&up)) return false;
    *wall=now.tv_sec;
    *boot=up.tv_sec;
    return true;
}

/* Wake at the start of the wanted second, or soon enough to notice changes. */
static int pause_ms(int64_t due)
{
    struct timespec now;
    if (!due || clock_gettime(CLOCK_REALTIME,&now)) return IDLE_MS;
    int64_t left=(due-now.tv_sec)*1000-now.tv_nsec/1000000;
    return left<0 ? 0 : left>IDLE_MS ? IDLE_MS : (int)left;
}

static bool private_dir(const char *path,uid_t uid,struct stat *st)
{
    return !lstat(path,st) && S_ISDIR(st->st_mode) && !(st->st_mode&0077) &&
        (uid==(uid_t)-1 || st->st_uid==uid);
}

static int record(int fd,const char *state,const char *runtime)
{
    static Link link;
    static Recorder r;
    struct stat st;
    link.fd=fd;
    if (!private_dir(".",geteuid(),&st) || !private_dir(runtime,geteuid(),&st)) {
        fprintf(stderr,"kahaf-traffic: %s or the runtime directory is not private\n",state);
        return 1;
    }
    r.probe=(Probe){&link,set,take,clocks};
    TrafficState shown={0};
    while (!link.stop && !link.failed) {
        int64_t due=recorder_step(&r);
        TrafficState now=r.state;
        now.beat=shown.beat;
        if (r.state.beat-shown.beat>=BEAT || memcmp(&now,&shown,sizeof now)) {
            /* The panel shows "off" when this fails. Counting goes on. */
            traffic_state_write(runtime,&r.state);
            shown=r.state;
        }
        if (!link.stop && !link.failed && receive(&link,pause_ms(due))) break;
    }
    /* One second can hold one reading. Wait for the next before the last. */
    if (r.counting && !link.failed) poll(NULL,0,pause_ms(r.last+1));
    recorder_stop(&r);
    traffic_state_clear(runtime);
    return link.stop && !link.failed ? 0 : 1;
}

static int serve(int fd,pid_t child,const char *interface)
{
    static MeterTable table;
    static MeterRequest request;
    static MeterReply reply;
    snprintf(table.device,sizeof table.device,"%s",interface);
    sigset_t set;
    sigemptyset(&set);
    sigaddset(&set,SIGTERM);
    sigaddset(&set,SIGINT);
    int signals=signalfd(-1,&set,SFD_CLOEXEC|SFD_NONBLOCK);
    bool ok=signals>=0 && meter_remove(),stopping=false;
    if (!ok) fprintf(stderr,"kahaf-traffic: nft cannot manage the netdev table\n");
    while (ok) {
        struct pollfd p[]={{fd,POLLIN,0},{signals,POLLIN,0}};
        if (poll(p,2,-1)<0) { if (errno==EINTR) continue; break; }
        struct signalfd_siginfo info;
        if (p[1].revents && read(signals,&info,sizeof info)==(ssize_t)sizeof info && !stopping) {
            stopping=true;
            if (send(fd,halt,sizeof halt,MSG_NOSIGNAL)<0) break;
        }
        if (!p[0].revents) continue;
        ssize_t n=recv(fd,&request,sizeof request,0);
        if (n<=0) break; /* The child is gone. */
        if (!meter_valid(&request,(size_t)n)) { ok=false; break; }
        meter_request(&table,&request,&reply);
        size_t size=offsetof(MeterReply,rows)+reply.count*sizeof *reply.rows;
        if (send(fd,&reply,size,MSG_NOSIGNAL)!=(ssize_t)size) break;
    }
    close(fd); /* Ends the child if it is still there. */
    bool removed=meter_remove();
    int status=1;
    while (waitpid(child,&status,0)<0 && errno==EINTR) {}
    return ok && removed && stopping && WIFEXITED(status) && !WEXITSTATUS(status) ? 0 : 1;
}

int main(int argc,char **argv)
{
    struct stat st;
    if (argc!=4 || argv[2][0]!='/' || argv[3][0]!='/' || strlen(argv[1])>15 ||
        !strcmp(argv[1],"lo") || geteuid() || !private_dir(argv[2],(uid_t)-1,&st) ||
        !st.st_uid || !st.st_gid || st.st_uid==NOBODY || chdir(argv[2])) {
        fprintf(stderr,"kahaf-traffic: needs root, an interface and private state\n");
        return 1;
    }
    umask(0077);
    /* Before touching the table: never disturb a running instance. Both
     * processes keep the lock, so a survivor still blocks a second start. */
    int lock=open(LOCK,O_CREAT|O_RDWR|O_NOFOLLOW|O_CLOEXEC,0600),pair[2];
    if (lock<0 || flock(lock,LOCK_EX|LOCK_NB)) {
        fprintf(stderr,"kahaf-traffic: already running\n");
        return 1;
    }
    sigset_t set;
    sigemptyset(&set);
    sigaddset(&set,SIGTERM);
    sigaddset(&set,SIGINT);
    pid_t parent=getpid(),child=-1;
    if (signal(SIGPIPE,SIG_IGN)==SIG_ERR || sigprocmask(SIG_BLOCK,&set,NULL) ||
        socketpair(AF_UNIX,SOCK_SEQPACKET|SOCK_CLOEXEC,0,pair) || (child=fork())<0) return 1;
    if (!child) {
        close(pair[0]);
        if (!restrict_to(st.st_uid,st.st_gid,false) || prctl(PR_SET_PDEATHSIG,SIGKILL,0,0,0) ||
            getppid()!=parent) _exit(1);
        _exit(record(pair[1],argv[2],argv[3]));
    }
    close(pair[1]);
    if (!restrict_to(NOBODY,NOBODY,true)) {
        fprintf(stderr,"kahaf-traffic: cannot drop privileges\n");
        close(pair[0]);
        waitpid(child,NULL,0);
        return 1;
    }
    return serve(pair[0],child,argv[1]);
}
