#define _GNU_SOURCE
/* kahaf ports INTERFACE STATE RUNTIME block|watch LEASES
 *
 * Keeps other address servers off the customer network, see rules.c. Started
 * as root by procd and splits at once:
 * parent  user nobody with CAP_NET_ADMIN only. Runs nft with text that it
 *         generates itself and keeps cabled sockets apart.
 * child   the owner of the state directory with no capability. Writes what the
 *         parent found for the panel, and keeps a copy of the lease file.
 * It knows no customer and opens no database. A clean stop removes the table.
 *
 * Sockets of one switch exchange packets in hardware, where no rule sees them.
 * So cabled ports of the customer bridge are isolated from each other: they
 * reach the router and the Wi-Fi, but not one another. */
#include "addresses.h"
#include "rules.h"
#include "../traffic/split.h"
#include <arpa/inet.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <linux/if_link.h>
#include <linux/netlink.h>
#include <linux/rtnetlink.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/ioctl.h>
#include <sys/prctl.h>
#include <sys/signalfd.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#ifndef LOCK
#define LOCK "/var/run/kahaf-ports.lock"
#endif
#ifndef PORTS_VERIFY /* Shorter only in tests/ports_service.sh. */
#define PORTS_VERIFY 10
#endif
/* Only wireless interfaces have it. Tests replace it when they build. */
#ifndef PORTS_RADIO
#define PORTS_RADIO "/sys/class/net/%s/phy80211"
#endif
#define PORTS_LOOK 2

static char listing[NFT_TEXT];
static char isolated[PORTS_MAX][IF_NAMESIZE]; /* by us, so that a stop can undo it */

static int64_t boot(void)
{
    struct timespec now;
    return clock_gettime(CLOCK_BOOTTIME,&now) ? 0 : now.tv_sec;
}

static bool exists(const char *format,const char *name)
{
    char path[128];
    int n=snprintf(path,sizeof path,format,name);
    return n>0 && n<(int)sizeof path && !access(path,F_OK);
}

static bool add(Ports *p,const char *name)
{
    size_t n=strlen(name);
    if (!n || n>=IF_NAMESIZE || p->count==PORTS_MAX || strspn(name,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.-")!=n) return false;
    Port *one=&p->rows[p->count];
    memset(one,0,sizeof *one);
    memcpy(one->name,name,n+1);
    one->index=if_nametoindex(name);
    one->via=exists(PORTS_RADIO,name) ? 2 : 1; /* enum NearbyVia */
    if (one->index) p->count++;
    return one->index;
}

static int order(const void *a,const void *b) { return strcmp(((const Port *)a)->name,((const Port *)b)->name); }

/* The ports now, in a fixed order, and the addresses of the interface itself. */
static bool look(const char *device,bool block,Ports *p)
{
    memset(p,0,sizeof *p);
    p->block=block;
    if (exists("/sys/class/net/%s/bridge",device)) {
        char path[64];
        snprintf(path,sizeof path,"/sys/class/net/%s/brif",device);
        DIR *all=opendir(path);
        if (!all) return false;
        bool ok=true;
        for (struct dirent *one;ok && (one=readdir(all));) if (one->d_name[0]!='.') ok=add(p,one->d_name);
        closedir(all);
        if (!ok) return false;
        qsort(p->rows,p->count,sizeof *p->rows,order);
    } else {
        /* Without a bridge nothing passes between customers here. A VLAN on a
         * bridge shares its ports with other networks, so those stay alone and
         * the panel only gets a hint. */
        if (!add(p,device)) return false;
        if (exists("/proc/net/vlan/%s",device)) p->block=false;
    }
    int fd=socket(AF_INET,SOCK_DGRAM|SOCK_CLOEXEC,0);
    struct ifreq r={0};
    memcpy(r.ifr_name,device,strlen(device)+1);
    bool ok=fd>=0 && !ioctl(fd,SIOCGIFHWADDR,&r);
    if (fd>=0) close(fd);
    memcpy(p->mac,r.ifr_hwaddr.sa_data,6);
    struct ifaddrs *addresses=NULL;
    if (!ok || getifaddrs(&addresses)) return false;
    for (struct ifaddrs *a=addresses;a;a=a->ifa_next)
        if (a->ifa_addr && a->ifa_addr->sa_family==AF_INET && !strcmp(a->ifa_name,device) && p->own<PORTS_OWN)
            memcpy(p->address[p->own++],&((struct sockaddr_in *)(void *)a->ifa_addr)->sin_addr,4);
    freeifaddrs(addresses);
    return true;
}

/* The same as "bridge link set dev NAME isolated on". */
static bool isolate(unsigned index,bool on)
{
    struct {
        struct nlmsghdr head;
        struct ifinfomsg body;
        struct rtattr outer,inner;
        unsigned char value,pad[3];
    } ask={
        .head={.nlmsg_len=sizeof ask,.nlmsg_type=RTM_SETLINK,.nlmsg_flags=NLM_F_REQUEST|NLM_F_ACK,.nlmsg_seq=1},
        .body={.ifi_family=AF_BRIDGE,.ifi_index=(int)index},
        .outer={.rta_len=sizeof ask.outer+sizeof ask.inner+4,.rta_type=IFLA_PROTINFO|NLA_F_NESTED},
        .inner={.rta_len=sizeof ask.inner+1,.rta_type=IFLA_BRPORT_ISOLATED},.value=on};
    union { struct nlmsghdr head; char bytes[4096]; } answer;
    struct timeval limit={.tv_sec=2};
    int fd=socket(AF_NETLINK,SOCK_RAW|SOCK_CLOEXEC,NETLINK_ROUTE);
    ssize_t n=-1;
    if (fd>=0 && !setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&limit,sizeof limit) &&
        send(fd,&ask,sizeof ask,0)==(ssize_t)sizeof ask) n=recv(fd,&answer,sizeof answer,0);
    if (fd>=0) close(fd);
    struct nlmsgerr e;
    if (n<(ssize_t)NLMSG_LENGTH(sizeof e) || answer.head.nlmsg_type!=NLMSG_ERROR) return false;
    memcpy(&e,NLMSG_DATA(&answer.head),sizeof e);
    return !e.error;
}

static bool apart(const char *name)
{
    char path[64],value=0;
    snprintf(path,sizeof path,"/sys/class/net/%s/brport/isolated",name);
    int fd=open(path,O_RDONLY|O_CLOEXEC);
    bool ok=fd>=0 && read(fd,&value,1)==1 && value=='1';
    if (fd>=0) close(fd);
    return ok;
}

/* A network restart takes the setting away, so look again every time. */
static bool separate(const char *device,const Ports *p)
{
    size_t cabled=0;
    bool ok=true;
    if (!p->block || !exists("/sys/class/net/%s/bridge",device)) return true;
    for (size_t i=0;i<p->count;i++) cabled+=p->rows[i].via==1;
    for (size_t i=0;cabled>1 && i<p->count;i++) {
        const Port *one=&p->rows[i];
        if (one->via!=1 || apart(one->name)) continue;
        if (!isolate(one->index,true)) { ok=false; continue; }
        size_t k=0;
        while (k<PORTS_MAX && isolated[k][0] && strcmp(isolated[k],one->name)) k++;
        if (k<PORTS_MAX) memcpy(isolated[k],one->name,IF_NAMESIZE);
    }
    return ok;
}

static void join(void)
{
    for (size_t i=0;i<PORTS_MAX && isolated[i][0];i++) {
        unsigned index=if_nametoindex(isolated[i]);
        if (index) isolate(index,false);
    }
}

static void tell(const ForeignState *before,const ForeignState *now)
{
    static const char *const what[]={"","gives out addresses as","announces itself as an IPv6 router","uses the router's address"};
    for (size_t i=0;i<now->count;i++) {
        const ForeignRow *r=&now->rows[i];
        bool known=false;
        for (size_t k=0;k<before->count;k++) known|=before->rows[k].kind==r->kind && !memcmp(before->rows[k].mac,r->mac,6);
        char address[INET_ADDRSTRLEN]="";
        if (r->kind!=FOREIGN_IPV6) inet_ntop(AF_INET,r->address,address,sizeof address);
        if (!known) fprintf(stderr,"kahaf-ports: a device on %s, %02x:%02x:%02x:%02x:%02x:%02x, %s %s\n",r->port,
                            r->mac[0],r->mac[1],r->mac[2],r->mac[3],r->mac[4],r->mac[5],what[r->kind],address);
    }
}

static bool install(const Ports *p)
{
    size_t length=p->count ? ports_create(p,listing,sizeof listing) : 0;
    return p->count ? nft_apply(listing,length) : nft_remove(PORTS_TABLE);
}

static int serve(int fd,pid_t child,const char *device,bool block)
{
    static Ports have,now;
    static ForeignState state,before;
    sigset_t set;
    sigemptyset(&set);
    sigaddset(&set,SIGTERM);
    sigaddset(&set,SIGINT);
    int signals=signalfd(-1,&set,SFD_CLOEXEC);
    bool valid=false,apart_ok=true,stopping=false,said=false;
    int64_t listed=0,sent=0;
    while (signals>=0 && !stopping) {
        int64_t at=boot();
        before=state;
        bool seen=look(device,block,&now);
        if (!seen || memcmp(&now,&have,sizeof now)) {
            /* What the old table has seen is not lost with it. */
            if (valid && nft_list(PORTS_TABLE,listing)) ports_parse(listing,&have,at,&state);
            have=now;
            valid=seen && install(&have);
            listed=0;
        }
        if (valid && at-listed>=PORTS_VERIFY) {
            valid=!have.count || (nft_list(PORTS_TABLE,listing) && ports_parse(listing,&have,at,&state));
            if (!valid) valid=install(&have); /* Somebody removed or changed it. */
            else listed=at;
        }
        /* After a failure everything is tried again. */
        if (!valid) memset(&have,0,sizeof have);
        else apart_ok=separate(device,&have);
        while (state.count && at-state.rows[state.count-1].last>FOREIGN_KEEP) state.count--;
        tell(&before,&state);
        bool fine=valid && apart_ok;
        if (seen && !fine && !said) fprintf(stderr,"kahaf-ports: the rules cannot be installed. Will retry\n");
        said=seen && !fine;
        state.mode=!seen ? FOREIGN_OFF : !fine ? FOREIGN_FAILED : have.block ? FOREIGN_BLOCKED : FOREIGN_WATCHED;
        if (at-sent>=FOREIGN_BEAT || state.mode!=before.mode || state.count!=before.count) {
            state.beat=sent=at;
            if (send(fd,&state,sizeof state,MSG_NOSIGNAL)!=(ssize_t)sizeof state) break;
        }
        struct pollfd p[]={{fd,POLLIN,0},{signals,POLLIN,0}};
        int rc=poll(p,2,PORTS_LOOK*1000);
        if (rc<0 && errno!=EINTR) break;
        if (rc>0 && p[0].revents) break; /* The child is gone. */
        stopping=rc>0 && p[1].revents;
    }
    close(fd); /* Ends the child. */
    while (waitpid(child,NULL,0)<0 && errno==EINTR) {}
    if (!stopping) {
        fprintf(stderr,"kahaf-ports: stopped unexpectedly. The last rules stay in place\n");
        return 1;
    }
    join();
    return nft_remove(PORTS_TABLE) ? 0 : 1;
}

static int keep(int fd,const char *directory,const char *runtime,const char *leases)
{
    static Addressbook book;
    ForeignState state;
    ssize_t n;
    while ((n=recv(fd,&state,sizeof state,0))==(ssize_t)sizeof state) {
        if (state.mode==FOREIGN_OFF) foreign_clear(runtime);
        else foreign_write(runtime,&state);
        addresses_keep(&book,leases,directory,boot(),false);
    }
    foreign_clear(runtime);
    addresses_keep(&book,leases,directory,boot(),true);
    return n ? 1 : 0;
}

int main(int argc,char **argv)
{
    struct stat st,run;
    size_t n=argc==6 ? strlen(argv[1]) : 0;
    if (!n || n>=IF_NAMESIZE || strspn(argv[1],"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.-")!=n ||
        argv[1][0]=='.' || !strcmp(argv[1],"lo") || (strcmp(argv[4],"block") && strcmp(argv[4],"watch")) || geteuid() ||
        argv[2][0]!='/' || argv[3][0]!='/' || argv[5][0]!='/' || !split_private(argv[2],(uid_t)-1,&st) || !st.st_uid || !st.st_gid ||
        st.st_uid==NOBODY || !split_private(argv[3],st.st_uid,&run) || chdir("/")) {
        fprintf(stderr,"kahaf-ports: needs root, an interface, private state and valid options\n");
        return 1;
    }
    umask(0077);
    int lock=open(LOCK,O_CREAT|O_RDWR|O_NOFOLLOW|O_CLOEXEC,0600),pair[2];
    if (lock<0 || flock(lock,LOCK_EX|LOCK_NB)) {
        fprintf(stderr,"kahaf-ports: already running\n");
        return 1;
    }
    sigset_t set;
    sigemptyset(&set);
    sigaddset(&set,SIGTERM);
    sigaddset(&set,SIGINT);
    pid_t child=-1;
    if (signal(SIGPIPE,SIG_IGN)==SIG_ERR || sigprocmask(SIG_BLOCK,&set,NULL) ||
        socketpair(AF_UNIX,SOCK_SEQPACKET|SOCK_CLOEXEC,0,pair) || (child=fork())<0) return 1;
    if (!child) {
        close(pair[0]);
        if (!split_drop(st.st_uid,st.st_gid,false)) _exit(1);
        _exit(keep(pair[1],argv[2],argv[3],argv[5]));
    }
    close(pair[1]);
    if (!split_drop(NOBODY,NOBODY,true)) {
        fprintf(stderr,"kahaf-ports: cannot drop privileges\n");
        close(pair[0]);
        waitpid(child,NULL,0);
        return 1;
    }
    return serve(pair[0],child,argv[1],!strcmp(argv[4],"block"));
}
