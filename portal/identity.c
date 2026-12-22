#define _GNU_SOURCE
#include "identity.h"
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/neighbour.h>
#include <linux/rtnetlink.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/timex.h>
#include <time.h>
#include <unistd.h>

/* busybox ntpd leaves STA_UNSYNC set. Its hotplug event creates this file in
 * volatile storage, in a directory only root can write. */
#ifndef CLOCK_MARK
#define CLOCK_MARK "/var/run/kahaf-clock"
#endif
#define LEASE_BYTES 131072

bool clock_trusted(void)
{
    struct timex t={0};
    int state=adjtimex(&t);
    if (state>=0 && state!=TIME_ERROR && !(t.status&STA_UNSYNC)) return true;
    struct stat st;
    return !lstat(CLOCK_MARK,&st) && S_ISREG(st.st_mode) && !st.st_uid && !(st.st_mode&0022);
}

enum Seen neighbour(unsigned interface,uint32_t peer,uint8_t mac[6])
{
    struct {
        struct nlmsghdr head;
        struct ndmsg body;
        struct rtattr attr;
        uint32_t address;
    } ask={
        .head={.nlmsg_len=sizeof ask,.nlmsg_type=RTM_GETNEIGH,.nlmsg_flags=NLM_F_REQUEST,.nlmsg_seq=1},
        .body={.ndm_family=AF_INET,.ndm_ifindex=(int)interface},
        .attr={.rta_len=RTA_LENGTH(4),.rta_type=NDA_DST},
        .address=htonl(peer)
    };
    union { struct nlmsghdr head; char bytes[1024]; } answer={0};
    struct sockaddr_nl from={.nl_family=AF_NETLINK};
    socklen_t size=sizeof from;
    int fd=socket(AF_NETLINK,SOCK_RAW|SOCK_CLOEXEC,NETLINK_ROUTE);
    if (fd<0) return UNCERTAIN;
    ssize_t n=-1;
    if (!setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&(struct timeval){.tv_usec=500000},sizeof(struct timeval)) &&
        sendto(fd,&ask,sizeof ask,0,(struct sockaddr *)&from,sizeof from)==(ssize_t)sizeof ask)
        n=recvfrom(fd,&answer,sizeof answer,0,(struct sockaddr *)&from,&size);
    close(fd);
    if (n<(ssize_t)sizeof answer.head || from.nl_pid || !NLMSG_OK(&answer.head,(size_t)n) ||
        answer.head.nlmsg_seq!=1) return UNCERTAIN;
    if (answer.head.nlmsg_type==NLMSG_ERROR) {
        struct nlmsgerr *e=NLMSG_DATA(&answer.head);
        return answer.head.nlmsg_len>=NLMSG_LENGTH(sizeof *e) && e->error==-ENOENT ? STRANGER : UNCERTAIN;
    }
    if (answer.head.nlmsg_type!=RTM_NEWNEIGH ||
        answer.head.nlmsg_len<NLMSG_LENGTH(sizeof(struct ndmsg))) return UNCERTAIN;
    struct ndmsg *entry=NLMSG_DATA(&answer.head);
    /* Answering this connection has just used the entry, so a stale one means
     * nothing at that address has confirmed it. */
    if (entry->ndm_family!=AF_INET || entry->ndm_ifindex!=(int)interface ||
        (entry->ndm_flags&NTF_PROXY) ||
        !(entry->ndm_state&(NUD_REACHABLE|NUD_DELAY|NUD_PROBE|NUD_PERMANENT))) return STRANGER;
    bool same=false,link=false;
    int left=(int)(answer.head.nlmsg_len-NLMSG_LENGTH(sizeof *entry));
    for (struct rtattr *a=(struct rtattr *)((char *)entry+NLMSG_ALIGN(sizeof *entry));
         RTA_OK(a,left);a=RTA_NEXT(a,left)) {
        if (a->rta_type==NDA_DST && RTA_PAYLOAD(a)==4) same=!memcmp(RTA_DATA(a),&ask.address,4);
        if (a->rta_type==NDA_LLADDR && RTA_PAYLOAD(a)==6) {
            memcpy(mac,RTA_DATA(a),6);
            link=true;
        }
    }
    return same && link ? KNOWN : STRANGER;
}

static bool same(const struct stat *a,const struct stat *b)
{
    return a->st_dev==b->st_dev && a->st_ino==b->st_ino && a->st_size==b->st_size &&
        a->st_mtim.tv_sec==b->st_mtim.tv_sec && a->st_mtim.tv_nsec==b->st_mtim.tv_nsec;
}

/* dnsmasq rewrites its file in place. Accept only a copy that did not change
 * while it was read. */
static char *snapshot(const char *path)
{
    int fd=open(path,O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC);
    if (fd<0) return NULL;
    struct stat before,after,named;
    char *data=NULL;
    if (!fstat(fd,&before) && S_ISREG(before.st_mode) && before.st_nlink==1 &&
        !(before.st_mode&0022) && before.st_size<=LEASE_BYTES)
        data=malloc((size_t)before.st_size+1);
    size_t used=0;
    while (data && used<(size_t)before.st_size) {
        ssize_t n=read(fd,data+used,(size_t)before.st_size-used);
        if (n<0 && errno==EINTR) continue;
        if (n<=0) break;
        used+=(size_t)n;
    }
    if (data && (used!=(size_t)before.st_size || fstat(fd,&after) || lstat(path,&named) ||
                 !same(&before,&after) || !same(&after,&named) || memchr(data,0,used) ||
                 (used && data[used-1]!='\n'))) {
        free(data);
        data=NULL;
    }
    if (data) data[used]=0;
    close(fd);
    return data;
}

enum Seen leases_for(const char *path,uint32_t peer,const uint8_t mac[6],
                     uint32_t gateway,uint64_t now,LeaseTable *out)
{
    *out=(LeaseTable){0};
    char *data=NULL,*rows=NULL,wanted[18];
    for (int i=0;i<4 && !data;i++) {
        if (i) nanosleep(&(struct timespec){.tv_nsec=15000000},NULL);
        data=snapshot(path);
    }
    if (!data) return UNCERTAIN;
    snprintf(wanted,sizeof wanted,"%02x:%02x:%02x:%02x:%02x:%02x",
             mac[0],mac[1],mac[2],mac[3],mac[4],mac[5]);
    size_t size=0;
    FILE *f=open_memstream(&rows,&size);
    bool ok=f!=NULL;
    char *next=data;
    while (ok && *next) {
        char *line=next,*part[5],*save=NULL;
        next=strchr(line,'\n');
        *next++=0;
        /* Only DHCPv6 rows follow this line. */
        if (!strncmp(line,"duid ",5)) break;
        int n=0;
        for (char *p=strtok_r(line," ",&save);p && n<5;p=strtok_r(NULL," ",&save)) part[n++]=p;
        struct in_addr address;
        if (n<4 || strlen(part[0])>19 || strspn(part[0],"0123456789")!=strlen(part[0]) ||
            inet_pton(AF_INET,part[2],&address)!=1) { ok=false; break; }
        if (ntohl(address.s_addr)!=peer && strcasecmp(part[1],wanted)) continue;
        /* Zero is dnsmasq's form of an unlimited lease. It is current now. */
        if (!strcmp(part[0],"0")) fprintf(f,"%llu",(unsigned long long)now+1);
        else fputs(part[0],f);
        fprintf(f," %s %s * *\n",part[1],part[2]);
    }
    free(data);
    if (f && fclose(f)) ok=false;
    enum Seen seen=UNCERTAIN;
    if (ok) {
        f=size ? fmemopen(rows,size,"r") : NULL;
        if (!size) seen=STRANGER;
        else if (f) {
            /* A malformed or foreign row about this device is a conflict. */
            seen=lease_update(out,f,gateway,1,now)==LEASE_OK ? KNOWN : STRANGER;
            fclose(f);
        }
    }
    free(rows);
    if (seen!=KNOWN) return seen;
    const Lease *lease=lease_lookup(out,mac,now);
    return lease && lease->address==peer ? KNOWN : STRANGER;
}
