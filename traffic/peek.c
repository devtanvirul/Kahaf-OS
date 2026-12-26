#define _GNU_SOURCE
#include "peek.h"
#include <endian.h>
#include <errno.h>
#include <linux/netfilter/nf_tables.h>
#include <linux/netfilter/nfnetlink.h>
#include <linux/netlink.h>
#include <net/if.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#define TABLE "kahaf_usage"
enum { ETHERNET=14, ROOM=32768, LARGEST_NAME=24, FAMILY_NETDEV=5, OBJECT_COUNTER=1 };

typedef struct { const unsigned char *at; size_t left; } Walk;

/* One attribute at a time. False at the end and for a broken length. */
static bool next(Walk *w,unsigned *type,const unsigned char **data,size_t *size)
{
    struct nlattr a;
    if (w->left<sizeof a) return false;
    memcpy(&a,w->at,sizeof a);
    if (a.nla_len<sizeof a || a.nla_len>w->left) return false;
    *type=a.nla_type&NLA_TYPE_MASK;
    *data=w->at+NLA_HDRLEN;
    *size=a.nla_len-NLA_HDRLEN;
    size_t step=NLA_ALIGN(a.nla_len);
    if (step>w->left) step=w->left;
    w->at+=step;
    w->left-=step;
    return true;
}

static bool wide(const unsigned char *data,size_t size,uint64_t *out)
{
    uint64_t v;
    if (size!=sizeof v) return false;
    memcpy(&v,data,sizeof v);
    *out=be64toh(v);
    return *out<=INT64_MAX;
}

/* "u7" or "d7". */
static bool named(const unsigned char *data,size_t size,int *side,uint64_t *key)
{
    if (size<3 || size>LARGEST_NAME || data[size-1] || (*data!='u' && *data!='d')) return false;
    *side=*data=='d';
    *key=0;
    for (size_t i=1;i<size-1;i++) {
        if (data[i]<'0' || data[i]>'9' || *key>(INT64_MAX-9)/10) return false;
        *key=*key*10+(unsigned)(data[i]-'0');
    }
    return true;
}

typedef struct { const MeterTable *table; Reading *rows; unsigned char seen[METER_MAX]; size_t found,hint; } Take;

static bool object(Take *t,const unsigned char *data,size_t size)
{
    if (size<sizeof(struct nfgenmsg)) return false;
    Walk w={data+NLMSG_ALIGN(sizeof(struct nfgenmsg)),size-NLMSG_ALIGN(sizeof(struct nfgenmsg))};
    unsigned type;
    const unsigned char *at;
    int side=-1;
    uint64_t key=0,bytes=0,packets=0;
    int counted=0;
    bool ours=false;
    while (next(&w,&type,&at,&size)) {
        if (type==NFTA_OBJ_TABLE) ours=size==sizeof TABLE && !memcmp(at,TABLE,size);
        else if (type==NFTA_OBJ_NAME) { if (!named(at,size,&side,&key)) return false; }
        else if (type==NFTA_OBJ_DATA) {
            Walk inner={at,size};
            while (next(&inner,&type,&at,&size)) {
                if (type==NFTA_COUNTER_BYTES && wide(at,size,&bytes)) counted|=1;
                if (type==NFTA_COUNTER_PACKETS && wide(at,size,&packets)) counted|=2;
            }
        }
    }
    if (!ours) return true; /* An older kernel may ignore the filter. */
    if (side<0 || counted!=3) return false;
    size_t i=t->hint,count=t->table->count;
    for (size_t k=0;k<count && t->table->rows[i%count].key!=key;k++) i++;
    if (!count || t->table->rows[i%=count].key!=key || (t->seen[i]&(1<<side))) return false;
    t->hint=i;
    t->seen[i]|=(unsigned char)(1<<side);
    /* Egress sees the Ethernet header, as in meter_parse. */
    if (side && (packets>INT64_MAX/ETHERNET || bytes<packets*ETHERNET)) return false;
    if (side) t->rows[i].down=bytes-packets*ETHERNET;
    else t->rows[i].up=bytes;
    t->found++;
    return true;
}

static bool request(int fd)
{
    struct {
        struct nlmsghdr head;
        struct nfgenmsg family;
        struct { struct nlattr a; char name[12]; } table;
        struct { struct nlattr a; uint32_t value; } type;
    } m={0};
    _Static_assert(sizeof TABLE==sizeof m.table.name,"no padding needed");
    m.head=(struct nlmsghdr){.nlmsg_len=sizeof m,.nlmsg_type=NFNL_SUBSYS_NFTABLES<<8|NFT_MSG_GETOBJ,
                             .nlmsg_flags=NLM_F_REQUEST|NLM_F_DUMP,.nlmsg_seq=1};
    m.family=(struct nfgenmsg){.nfgen_family=FAMILY_NETDEV,.version=NFNETLINK_V0};
    m.table.a=(struct nlattr){sizeof m.table,NFTA_OBJ_TABLE};
    memcpy(m.table.name,TABLE,sizeof TABLE);
    m.type.a=(struct nlattr){sizeof m.type,NFTA_OBJ_TYPE};
    m.type.value=htobe32(OBJECT_COUNTER);
    struct sockaddr_nl kernel={.nl_family=AF_NETLINK};
    return sendto(fd,&m,sizeof m,0,(struct sockaddr *)&kernel,sizeof kernel)==(ssize_t)sizeof m;
}

/* 1 done, 0 more to come, -1 useless. */
static int message(Take *t,const unsigned char *buffer,size_t left)
{
    while (left>=sizeof(struct nlmsghdr)) {
        struct nlmsghdr h;
        memcpy(&h,buffer,sizeof h);
        /* A table that changed during the dump may have been read in halves. */
        if (h.nlmsg_len<sizeof h || h.nlmsg_len>left || h.nlmsg_type==NLMSG_ERROR ||
            (h.nlmsg_flags&NLM_F_DUMP_INTR)) return -1;
        if (h.nlmsg_type==NLMSG_DONE) return 1;
        if (h.nlmsg_type==(NFNL_SUBSYS_NFTABLES<<8|NFT_MSG_NEWOBJ) &&
            !object(t,buffer+NLMSG_HDRLEN,h.nlmsg_len-NLMSG_HDRLEN)) return -1;
        size_t step=NLMSG_ALIGN(h.nlmsg_len);
        if (step>=left) return 0;
        buffer+=step;
        left-=step;
    }
    return 0;
}

bool meter_peek(const MeterTable *table,Reading *rows)
{
    static unsigned char buffer[ROOM];
    static Take t;
    if (!table->valid || !table->count || if_nametoindex(table->device)!=table->index) return false;
    t=(Take){.table=table,.rows=rows};
    for (size_t i=0;i<table->count;i++) rows[i]=(Reading){table->rows[i].key,0,0};
    int fd=socket(AF_NETLINK,SOCK_RAW|SOCK_CLOEXEC,NETLINK_NETFILTER),state=0;
    if (fd<0) return false;
    struct timeval limit={2,0};
    if (setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&limit,sizeof limit) || !request(fd)) state=-1;
    while (!state) {
        struct sockaddr_nl from={0};
        socklen_t size=sizeof from;
        ssize_t n=recvfrom(fd,buffer,sizeof buffer,MSG_TRUNC,(struct sockaddr *)&from,&size);
        if (n<0 && errno==EINTR) continue;
        if (n<=0 || (size_t)n>sizeof buffer || from.nl_pid) state=-1;
        else state=message(&t,buffer,(size_t)n);
    }
    close(fd);
    return state==1 && t.found==2*table->count;
}
