#define _GNU_SOURCE
/* kahaf traffic INTERFACE STATE RUNTIME
 *
 * Started as root by procd. It splits at once:
 * parent  user nobody with CAP_NET_ADMIN only. Runs nft with fixed arguments
 *         and text it generates itself. Never opens a database.
 * child   the owner of the state directory with no capability. Reads
 *         billing.db, writes usage.db and sends keys and MAC bytes only. */
#include "live.h"
#include "split.h"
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
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#ifndef LOCK
#define LOCK "/var/run/kahaf-traffic.lock"
#endif
enum { REPLY_MS=60000, IDLE_MS=2000, BEAT=30, LIVE_QUIET=150 };
static const char halt[4]="STOP";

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

static enum MeterResult fetch(Link *l,uint32_t op,Reading *rows,size_t *count)
{
    enum MeterResult rc=ask(l,op,NULL,0);
    *count=rc ? 0 : l->reply.count;
    memcpy(rows,l->reply.rows,*count*sizeof *rows);
    return rc;
}
static enum MeterResult take(void *context,Reading *rows,size_t *count) { return fetch(context,METER_READ,rows,count); }
static enum MeterResult peek(void *context,Reading *rows,size_t *count) { return fetch(context,METER_PEEK,rows,count); }

/* Wake at the start of the wanted second, or soon enough to notice changes. */
static int pause_ms(int64_t due)
{
    struct timespec now;
    if (!due || clock_gettime(CLOCK_REALTIME,&now)) return IDLE_MS;
    int64_t left=(due-now.tv_sec)*1000-now.tv_nsec/1000000;
    return left<0 ? 0 : left>IDLE_MS ? IDLE_MS : (int)left;
}

/* Waits for the next step of the recorder and takes live readings meanwhile.
 * They never delay a stored reading: none starts shortly before one is due.
 * True ends the service. */
static bool rest(Link *l,Live *live,const Recorder *r,const char *runtime,int64_t due)
{
    int64_t until=live_now()+pause_ms(due);
    for (;;) {
        int64_t left=until-live_now();
        if (left<=0) return receive(l,0)!=0;
        int wait=(int)left;
        if (left>LIVE_QUIET) {
            int next=live_step(live,r,runtime,peek,l);
            if (l->stop || l->failed) return true;
            left=until-live_now();
            wait=left<=0 ? 0 : next<left ? next : (int)left;
        }
        if (receive(l,wait) || l->stop) return true;
    }
}

static int record(int fd,const char *state,const char *runtime,int months)
{
    static Link link;
    static Recorder r;
    static Live live;
    struct stat st;
    link.fd=fd;
    if (!split_private(".",geteuid(),&st) || !split_private(runtime,geteuid(),&st)) {
        fprintf(stderr,"kahaf-traffic: %s or the runtime directory is not private\n",state);
        return 1;
    }
    r.probe=(Probe){&link,set,take,split_clock};
    r.months=months;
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
        if (!link.stop && !link.failed && rest(&link,&live,&r,runtime,due)) break;
    }
    /* One second can hold one reading. Wait for the next before the last. */
    if (r.counting && !link.failed) poll(NULL,0,pause_ms(r.last+1));
    recorder_stop(&r);
    live_clear(runtime);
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
    if ((argc!=4 && argc!=5) || argv[2][0]!='/' || argv[3][0]!='/' || strlen(argv[1])>15 ||
        !strcmp(argv[1],"lo") || geteuid() || !split_private(argv[2],(uid_t)-1,&st) ||
        !st.st_uid || !st.st_gid || st.st_uid==NOBODY || chdir(argv[2])) {
        fprintf(stderr,"kahaf-traffic: needs root, an interface and private state\n");
        return 1;
    }
    /* A limit that cannot be read must never delete anything. */
    int months=argc==5 && strspn(argv[4],"0123456789")==strlen(argv[4]) && strlen(argv[4])<4 ? atoi(argv[4]) : 0;
    if (months<3 || months>120) {
        if (argc==5 && strcmp(argv[4],"0")) fprintf(stderr,"kahaf-traffic: traffic_keep is not 3 to 120, keeping all history\n");
        months=0;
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
        if (!split_drop(st.st_uid,st.st_gid,false) || prctl(PR_SET_PDEATHSIG,SIGKILL,0,0,0) ||
            getppid()!=parent) _exit(1);
        _exit(record(pair[1],argv[2],argv[3],months));
    }
    close(pair[1]);
    if (!split_drop(NOBODY,NOBODY,true)) {
        fprintf(stderr,"kahaf-traffic: cannot drop privileges\n");
        close(pair[0]);
        waitpid(child,NULL,0);
        return 1;
    }
    return serve(pair[0],child,argv[1]);
}
