#define _GNU_SOURCE
/* kahaf policy INTERFACE STATE RUNTIME [ADDRESS PORT] [share DOWN UP]
 *
 * ADDRESS and PORT name the notice page for blocked devices and the reminder, see gate.c. DOWN
 * and UP are the speeds in Mbit/s that the customers share, see share.c.
 *
 * Started as root by procd. It splits at once:
 * parent  user nobody with CAP_NET_ADMIN only. Runs nft and tc with fixed
 *         arguments and text it generates itself. Never opens a database.
 * child   the owner of the state directory with no capability. Reads
 *         billing.db and sends keys and MAC bytes only.
 * A clean stop removes the table. After any other end the rules stay, and
 * the next start takes them over without an open moment. */
#include "decide.h"
#include "open.h"
#include "share.h"
#include "../traffic/split.h"
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/prctl.h>
#include <sys/signalfd.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#ifndef LOCK
#define LOCK "/var/run/kahaf-policy.lock"
#endif
enum { REPLY_MS=60000, IDLE_MS=2000 };

typedef struct { int fd; bool stop,failed; GateRequest request; GateReply reply; } Link;
static const char halt[1]="S"; /* shorter than any reply */

/* Handles the stop notice, which may arrive while waiting for a reply. */
static ssize_t receive(Link *l,int ms)
{
    struct pollfd p={l->fd,POLLIN,0};
    int rc=poll(&p,1,ms);
    if (rc<=0) return rc<0 && errno!=EINTR ? -1 : 0;
    ssize_t n=recv(l->fd,&l->reply,sizeof l->reply,0);
    if (n<=0) { l->failed=true; return -1; }
    if (n==(ssize_t)sizeof halt) { l->stop=true; return 0; }
    return n;
}

static enum GateResult ask(Link *l,uint32_t op,const Pass *rows,size_t count,bool *offload,uint32_t *share)
{
    l->request.op=op;
    l->request.count=(uint32_t)count;
    if (count) memcpy(l->request.rows,rows,count*sizeof *rows);
    size_t size=offsetof(GateRequest,rows)+count*sizeof *rows;
    if (l->failed || send(l->fd,&l->request,size,MSG_NOSIGNAL)!=(ssize_t)size) {
        l->failed=true;
        return GATE_FAILED;
    }
    ssize_t n=0;
    for (int waited=0;!n && waited<REPLY_MS;waited+=1000) n=receive(l,1000);
    if (n!=(ssize_t)sizeof l->reply || l->reply.result>GATE_FAILED) {
        l->failed=true;
        return GATE_FAILED;
    }
    *offload=l->reply.offload;
    *share=l->reply.share<SHARE_STATES ? l->reply.share : SHARE_FAILED;
    return l->reply.result;
}

static bool open_up(Link *l,const Opening *o)
{
    OpenRequest r={.op=GATE_ENDED,.count=(uint32_t)o->count,.pace=o->pace};
    memcpy(r.to,o->to,o->count*sizeof *o->to);
    size_t size=offsetof(OpenRequest,to)+o->count*sizeof *o->to;
    if (l->failed || send(l->fd,&r,size,MSG_NOSIGNAL)!=(ssize_t)size) l->failed=true;
    ssize_t n=0;
    for (int waited=0;!l->failed && !n && waited<REPLY_MS;waited+=1000) n=receive(l,1000);
    if (n!=(ssize_t)sizeof l->reply) l->failed=true;
    /* After a failure the next check finds the rules missing and installs them. */
    return !l->failed && l->reply.result==GATE_OK;
}

static enum GateResult set(void *link,const Pass *rows,size_t count,bool *offload,uint32_t *share)
{
    return ask(link,GATE_SET,rows,count,offload,share);
}

static enum GateResult check(void *link,bool *offload,uint32_t *share)
{
    return ask(link,GATE_CHECK,NULL,0,offload,share);
}

static int decide(int fd,const char *state,const char *runtime)
{
    static Link link;
    static Decider d;
    static Opening o={.fd=-1};
    struct stat st;
    link.fd=fd;
    if (!split_private(".",geteuid(),&st) || !split_private(runtime,geteuid(),&st)) {
        fprintf(stderr,"kahaf-policy: %s or the runtime directory is not private\n",state);
        return 1;
    }
    d.version=-1;
    d.probe=(GateProbe){&link,set,check,split_clock};
    AccessState shown={0};
    while (!link.stop && !link.failed) {
        opening_read(&o);
        d.keep=o.pace;
        decide_step(&d);
        if (!link.stop && !link.failed && opening_step(&o,d.state.beat,d.late>0)) o.told=open_up(&link,&o);
        AccessState now=d.state;
        now.beat=shown.beat;
        if (!link.failed && (d.state.beat-shown.beat>=ACCESS_BEAT || memcmp(&now,&shown,sizeof now))) {
            /* The panel reports a silent service when this fails. */
            access_state_write(runtime,&d.state);
            shown=d.state;
        }
        if (!link.stop && !link.failed && receive(&link,IDLE_MS)) break;
    }
    decide_stop(&d);
    /* Without a clean stop the file stays and soon counts as silent. */
    if (!link.stop || link.failed) return 1;
    access_state_clear(runtime);
    return 0;
}

static int serve(int fd,pid_t child,const Gate *start,Share *share)
{
    static Gate gate;
    static union { GateRequest rows; OpenRequest open; } request;
    gate=*start;
    sigset_t set;
    sigemptyset(&set);
    sigaddset(&set,SIGTERM);
    sigaddset(&set,SIGINT);
    int signals=signalfd(-1,&set,SFD_CLOEXEC|SFD_NONBLOCK);
    bool stopping=false;
    if (signals>=0) {
        gate_adopt(&gate);
        share_remove();
    }
    while (signals>=0) {
        struct pollfd p[]={{fd,POLLIN,0},{signals,POLLIN,0}};
        if (poll(p,2,-1)<0) { if (errno==EINTR) continue; break; }
        struct signalfd_siginfo info;
        if (p[1].revents && read(signals,&info,sizeof info)==(ssize_t)sizeof info && !stopping) {
            stopping=true;
            if (send(fd,halt,sizeof halt,MSG_NOSIGNAL)<0) break;
        }
        if (!p[0].revents) continue;
        ssize_t n=recv(fd,&request,sizeof request,0);
        GateReply reply={0};
        /* Anything else: the child is gone or broken. */
        if (n>=(ssize_t)sizeof request.open.op && request.open.op==GATE_ENDED) {
            if (!gate_open_valid(&request.open,(size_t)n)) break;
            gate_open(&gate,&request.open,&reply);
        } else {
            if (n<=0 || !gate_valid(&request.rows,(size_t)n)) break;
            gate_request(&gate,&request.rows,&reply);
            /* The line is shared by those who may use all of it. */
            if (!reply.result) reply.share=share_step(share,gate.rows,gate_passing(&gate),request.rows.op==GATE_SET);
        }
        if (send(fd,&reply,sizeof reply,MSG_NOSIGNAL)!=(ssize_t)sizeof reply) break;
    }
    close(fd); /* Ends the child if it is still there. */
    int status=1;
    while (waitpid(child,&status,0)<0 && errno==EINTR) {}
    if (!stopping) {
        fprintf(stderr,"kahaf-policy: stopped unexpectedly. The last rules stay in place\n");
        return 1;
    }
    share_remove();
    if (!gate_remove()) {
        fprintf(stderr,"kahaf-policy: nft cannot remove the rules\n");
        return 1;
    }
    return WIFEXITED(status) && !WEXITSTATUS(status) ? 0 : 1;
}

static unsigned number(const char *text)
{
    size_t n=strspn(text,"0123456789");
    return n && n<6 && !text[n] ? (unsigned)atoi(text) : UINT_MAX;
}

static bool options(int argc,char **argv,Gate *gate,Share *share)
{
    if (argc>=3 && !strcmp(argv[argc-3],"share")) {
        share->down=number(argv[argc-2]);
        share->up=number(argv[argc-1]);
        if (share->down>GATE_RATE || share->up>GATE_RATE) return false;
        argc-=3;
    }
    if (argc!=2) return !argc;
    gate->port=number(argv[1]);
    return gate->port>=1024 && gate->port<65536 && inet_pton(AF_INET,argv[0],gate->portal)==1;
}

int main(int argc,char **argv)
{
    static Gate gate;
    static Share share;
    struct stat st;
    if (argc<4 || !options(argc-4,argv+4,&gate,&share) || argv[2][0]!='/' || argv[3][0]!='/' || strlen(argv[1])>15 ||
        !strcmp(argv[1],"lo") || geteuid() || !split_private(argv[2],(uid_t)-1,&st) ||
        !st.st_uid || !st.st_gid || st.st_uid==NOBODY || chdir(argv[2])) {
        fprintf(stderr,"kahaf-policy: needs root, an interface, private state and valid options\n");
        return 1;
    }
    umask(0077);
    /* Both processes keep the lock, so a survivor still blocks a second start. */
    int lock=open(LOCK,O_CREAT|O_RDWR|O_NOFOLLOW|O_CLOEXEC,0600),pair[2];
    if (lock<0 || flock(lock,LOCK_EX|LOCK_NB)) {
        fprintf(stderr,"kahaf-policy: already running\n");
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
        _exit(decide(pair[1],argv[2],argv[3]));
    }
    close(pair[1]);
    if (!split_drop(NOBODY,NOBODY,true)) {
        fprintf(stderr,"kahaf-policy: cannot drop privileges\n");
        close(pair[0]);
        waitpid(child,NULL,0);
        return 1;
    }
    snprintf(gate.device,sizeof gate.device,"%s",argv[1]);
    memcpy(share.device,gate.device,sizeof share.device);
    return serve(pair[0],child,&gate,&share);
}
