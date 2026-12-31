#define _GNU_SOURCE
#include "nearby.h"
#include "extra.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/neighbour.h>
#include <linux/rtnetlink.h>
#include <net/if.h>
#include <openssl/crypto.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>

/* Where OpenWrt keeps the dnsmasq leases. Tests replace it when they build. */
#ifndef NEARBY_LEASES
#define NEARBY_LEASES "/tmp/dhcp.leases"
#endif

/* Only wireless interfaces have it. Tests replace it when they build. */
#ifndef NEARBY_RADIO
#define NEARBY_RADIO "/sys/class/net/%s/phy80211"
#endif

/* The bridge of the guest Wi-Fi, as control/guest.c names it. */
#define GUEST_BRIDGE "br-kguest"

typedef struct { unsigned index; NearbyRow *rows; size_t *count; } Table;
typedef void Reader(const struct nlmsghdr *head,const Table *table);

static NearbyRow *row_of(NearbyRow *rows,size_t *count,const unsigned char *mac)
{
    if ((mac[0]&1) || !memcmp(mac,(const unsigned char[6]){0},6)) return NULL;
    for (size_t i=0;i<*count;i++) if (!memcmp(rows[i].mac,mac,6)) return &rows[i];
    if (*count==NEARBY_MAX) return NULL;
    NearbyRow *r=&rows[(*count)++];
    *r=(NearbyRow){.state=NEARBY_LEASE,.age=-1};
    memcpy(r->mac,mac,6);
    return r;
}

static void neighbor(const struct nlmsghdr *head,const Table *table)
{
    const struct ndmsg *body=NLMSG_DATA(head);
    if (head->nlmsg_type!=RTM_NEWNEIGH || head->nlmsg_len<NLMSG_LENGTH(sizeof *body) ||
        (unsigned)body->ndm_ifindex!=table->index || (body->ndm_flags&NTF_PROXY) ||
        !(body->ndm_state&(NUD_REACHABLE|NUD_STALE|NUD_DELAY|NUD_PROBE))) return;
    const unsigned char *at=(const unsigned char *)body+NLMSG_ALIGN(sizeof *body),*mac=NULL,*address=NULL;
    int64_t age=-1;
    long ticks=sysconf(_SC_CLK_TCK);
    size_t left=head->nlmsg_len-NLMSG_LENGTH(sizeof *body);
    while (left>=sizeof(struct rtattr)) {
        struct rtattr a;
        memcpy(&a,at,sizeof a);
        if (a.rta_len<RTA_LENGTH(0) || a.rta_len>left) return;
        size_t bytes=a.rta_len-RTA_LENGTH(0);
        if (a.rta_type==NDA_LLADDR && bytes==6) mac=at+RTA_LENGTH(0);
        if (a.rta_type==NDA_DST && bytes==4 && body->ndm_family==AF_INET) address=at+RTA_LENGTH(0);
        struct nda_cacheinfo info;
        if (a.rta_type==NDA_CACHEINFO && bytes>=sizeof info && ticks>0) {
            memcpy(&info,at+RTA_LENGTH(0),sizeof info);
            age=info.ndm_confirmed/ticks;
        }
        if (RTA_ALIGN(a.rta_len)>=left) break;
        left-=RTA_ALIGN(a.rta_len);
        at+=RTA_ALIGN(a.rta_len);
    }
    NearbyRow *r=mac ? row_of(table->rows,table->count,mac) : NULL;
    if (!r) return;
    unsigned char state=body->ndm_state&NUD_REACHABLE ? NEARBY_NOW : NEARBY_RECENT;
    if (state<=r->state && address) memcpy(r->address,address,4);
    if (state<r->state) r->state=state;
    if (age>=0 && (r->age<0 || age<r->age)) r->age=age;
}

static void via(NearbyRow *r,const char *port)
{
    char mark[64];
    size_t n=strlen(port);
    if (!n || n>NEARBY_PORT) return;
    snprintf(mark,sizeof mark,NEARBY_RADIO,port);
    r->via=access(mark,F_OK) ? NEARBY_CABLE : NEARBY_WIFI;
    memcpy(r->port,port,n+1);
}

/* Where the bridge learned an address. The own addresses of its ports are
 * permanent entries and no devices. */
static void learned(const struct nlmsghdr *head,const Table *table)
{
    const struct ndmsg *body=NLMSG_DATA(head);
    if (head->nlmsg_type!=RTM_NEWNEIGH || head->nlmsg_len<NLMSG_LENGTH(sizeof *body) ||
        body->ndm_family!=AF_BRIDGE || (body->ndm_state&NUD_PERMANENT)) return;
    const unsigned char *at=(const unsigned char *)body+NLMSG_ALIGN(sizeof *body),*mac=NULL;
    uint32_t bridge=0;
    size_t left=head->nlmsg_len-NLMSG_LENGTH(sizeof *body);
    while (left>=sizeof(struct rtattr)) {
        struct rtattr a;
        memcpy(&a,at,sizeof a);
        if (a.rta_len<RTA_LENGTH(0) || a.rta_len>left) return;
        size_t bytes=a.rta_len-RTA_LENGTH(0);
        if (a.rta_type==NDA_LLADDR && bytes==6) mac=at+RTA_LENGTH(0);
        if (a.rta_type==NDA_MASTER && bytes==4) memcpy(&bridge,at+RTA_LENGTH(0),4);
        if (RTA_ALIGN(a.rta_len)>=left) break;
        left-=RTA_ALIGN(a.rta_len);
        at+=RTA_ALIGN(a.rta_len);
    }
    char port[IF_NAMESIZE];
    if (!mac || bridge!=table->index) return;
    for (size_t i=0;i<*table->count;i++)
        if (!memcmp(table->rows[i].mac,mac,6) && if_indextoname((unsigned)body->ndm_ifindex,port)) via(&table->rows[i],port);
}

static bool dump(unsigned char family,Reader *each,const Table *table)
{
    struct { struct nlmsghdr head; struct ndmsg body; } ask={
        .head={.nlmsg_len=sizeof ask,.nlmsg_type=RTM_GETNEIGH,.nlmsg_flags=NLM_F_REQUEST|NLM_F_DUMP,.nlmsg_seq=1},
        .body={.ndm_family=family}};
    static union { struct nlmsghdr head; char bytes[32768]; } answer;
    struct timeval limit={.tv_sec=2};
    int fd=socket(AF_NETLINK,SOCK_RAW|SOCK_CLOEXEC,NETLINK_ROUTE);
    bool ok=fd>=0 && !setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&limit,sizeof limit) &&
        send(fd,&ask,sizeof ask,0)==(ssize_t)sizeof ask;
    for (bool more=true;ok && more;) {
        struct sockaddr_nl from={0};
        socklen_t size=sizeof from;
        ssize_t got=recvfrom(fd,&answer,sizeof answer,MSG_TRUNC,(struct sockaddr *)&from,&size);
        if (got<0 && errno==EINTR) continue;
        if (got<=0 || (size_t)got>sizeof answer || from.nl_pid) { ok=false; break; }
        unsigned left=(unsigned)got;
        for (struct nlmsghdr *h=&answer.head;ok && more && NLMSG_OK(h,left);h=NLMSG_NEXT(h,left)) {
            if (h->nlmsg_type==NLMSG_DONE) more=false;
            else if (h->nlmsg_type==NLMSG_ERROR) ok=false;
            else each(h,table);
        }
    }
    if (fd>=0) close(fd);
    return ok;
}

/* "expiry mac address name client-id". Another network's lease is not shown:
 * its address never answers here, so only a lease whose MAC is a neighbour or
 * whose address lies beside one is added. */
static void leases(int64_t wall,NearbyRow *rows,size_t *count)
{
    int fd=open(NEARBY_LEASES,O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC);
    struct stat st;
    FILE *f=fd>=0 && !fstat(fd,&st) && S_ISREG(st.st_mode) ? fdopen(fd,"r") : NULL;
    if (!f) {
        if (fd>=0) close(fd);
        return;
    }
    char line[1024];
    size_t near=*count;
    for (int i=0;i<4096 && fgets(line,sizeof line,f);i++) {
        long long until;
        unsigned m[6],a[4];
        char name[256];
        if (sscanf(line,"%lld %2x:%2x:%2x:%2x:%2x:%2x %3u.%3u.%3u.%3u %255s",&until,m,m+1,m+2,m+3,m+4,m+5,
                   a,a+1,a+2,a+3,name)!=12 || (until && until<wall) || (a[0]|a[1]|a[2]|a[3])>255) continue;
        unsigned char mac[6],address[4];
        for (int k=0;k<6;k++) mac[k]=(unsigned char)m[k];
        for (int k=0;k<4;k++) address[k]=(unsigned char)a[k];
        bool here=false;
        for (size_t k=0;k<near && !here;k++)
            here=!memcmp(rows[k].mac,mac,6) || !memcmp(rows[k].address,address,3);
        NearbyRow *r=here ? row_of(rows,count,mac) : NULL;
        if (!r) continue;
        if (!memcmp(r->address,(const unsigned char[4]){0},4)) memcpy(r->address,address,4);
        size_t n=strlen(name);
        if (n>=NEARBY_NAME) n=NEARBY_NAME-1;
        if (strcmp(name,"*") && strspn(name,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._-")>=n) {
            memset(r->name,0,sizeof r->name);
            memcpy(r->name,name,n);
        }
    }
    fclose(f);
}

static bool bridged(const char *name)
{
    char path[64];
    snprintf(path,sizeof path,"/sys/class/net/%.15s/bridge",name);
    return !access(path,F_OK);
}

/* The bridge of a network that is a bridge or a VLAN on one. */
static unsigned bridge_of(const char *interface)
{
    char path[64];
    if (bridged(interface)) return if_nametoindex(interface);
    snprintf(path,sizeof path,"/sys/class/net/%.15s",interface);
    DIR *all=opendir(path);
    unsigned index=0;
    for (struct dirent *one;all && !index && (one=readdir(all));)
        if (!strncmp(one->d_name,"lower_",6) && bridged(one->d_name+6)) index=if_nametoindex(one->d_name+6);
    if (all) closedir(all);
    return index;
}

bool nearby_seen(const char *interface,NearbyRow rows[NEARBY_MAX],size_t *count)
{
    *count=0;
    unsigned index=*interface ? if_nametoindex(interface) : 0;
    return index && dump(AF_UNSPEC,neighbor,&(Table){index,rows,count});
}

static int order(const void *a,const void *b) { return memcmp(a,b,6); }

bool nearby_list(const char *interface,int64_t wall,NearbyRow rows[NEARBY_MAX],size_t *count)
{
    if (!nearby_seen(interface,rows,count)) return false;
    leases(wall,rows,count);
    /* Without a bridge everything arrives on the interface itself. A failure
     * here only leaves the connection unknown. */
    unsigned bridge=bridge_of(interface);
    if (bridge) dump(AF_BRIDGE,learned,&(Table){bridge,rows,count});
    else for (size_t i=0;i<*count;i++) if (rows[i].state!=NEARBY_LEASE) via(&rows[i],interface);
    qsort(rows,*count,sizeof *rows,order);
    return true;
}

static int owner_of(sqlite3 *db,const unsigned char *mac,uint64_t *owner)
{
    char hex[13];
    sqlite3_stmt *q=NULL;
    snprintf(hex,sizeof hex,"%02X%02X%02X%02X%02X%02X",mac[0],mac[1],mac[2],mac[3],mac[4],mac[5]);
    if (sqlite3_prepare_v2(db,"SELECT owner FROM device WHERE mac=?",-1,&q,NULL)) return DB_ERROR;
    int rc=sqlite3_bind_text(q,1,hex,-1,SQLITE_STATIC) ? SQLITE_ERROR : sqlite3_step(q);
    *owner=rc==SQLITE_ROW ? (uint64_t)sqlite3_column_int64(q,0) : 0;
    return sqlite3_finalize(q) || (rc!=SQLITE_ROW && rc!=SQLITE_DONE) ? DB_ERROR : OK;
}

size_t nearby_request(const char *customer,const char *home,Admin *admin,sqlite3 *db,
                      const unsigned char *in,size_t n,unsigned char *out,int64_t now,int64_t wall)
{
    static NearbyRow rows[NEARBY_MAX];
    out[0]=4;
    bool other=in[1]==NEARBY_OTHER;
    if (n!=(other ? 73u : 72u)) return 1;
    Ticket t;
    memcpy(&t,in+2,sizeof t);
    bool allowed=admin_authorized(admin,&t,now);
    OPENSSL_cleanse(&t,sizeof t);
    if (!allowed) { out[0]=2; return 1; }
    if (other && in[66]!=NEARBY_HOME && in[66]!=NEARBY_GUEST) return 1;
    const char *interface=!other ? customer : in[66]==NEARBY_HOME ? home : GUEST_BRIDGE;
    const unsigned char *after=in+66+other;
    size_t count,used=0;
    memset(out,0,NEARBY_REPLY);
    out[1]=nearby_list(interface,wall,rows,&count);
    if (!out[1]) return NEARBY_REPLY;
    for (size_t i=0;i<count && used<NEARBY_PAGE;i++) {
        if (memcmp(rows[i].mac,after,6)<=0) continue;
        unsigned char *p=out+3+NEARBY_ROW*used++;
        uint64_t owner;
        if (owner_of(db,rows[i].mac,&owner)) { out[0]=4; return 1; }
        memcpy(p,rows[i].mac,6);
        p[6]=rows[i].state;
        memcpy(p+7,rows[i].address,4);
        for (int k=0;k<8;k++) p[11+k]=(unsigned char)(owner>>(56-8*k));
        memcpy(p+19,rows[i].name,NEARBY_NAME);
        char hex[13];
        snprintf(hex,sizeof hex,"%02X%02X%02X%02X%02X%02X",p[0],p[1],p[2],p[3],p[4],p[5]);
        _Static_assert((int)NEARBY_NAME==(int)LABEL_BYTES,"a name of the owner fits");
        label_read(db,hex,(char *)p+19);
        p[19+NEARBY_NAME]=rows[i].via;
        memcpy(p+20+NEARBY_NAME,rows[i].port,NEARBY_PORT);
    }
    out[2]=(unsigned char)used;
    return NEARBY_REPLY;
}
