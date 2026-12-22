#define _GNU_SOURCE
/* The privileged side. It owns one table that only counts:
 *   table netdev kahaf_usage
 * Verdicts are limited to accept, which ends our own chain and nothing else.
 *
 * Upload is matched by source MAC on ingress and download by destination MAC
 * on egress of the customer interface. The egress frame carries the address
 * the router really delivered to, so NAT, IPv6 and reused IP addresses cannot
 * credit another customer, and no mark, conntrack entry or fw4 rule is used.
 *
 * Not included: router-destined and router-originated packets, broadcast,
 * multicast, ARP and frames switched between customers without routing.
 * Included although not delivered: uploads that the firewall drops later and
 * downloads dropped by a queue on the customer interface. Merged TCP segments
 * (GRO/GSO) carry one header, so their repeated headers are not counted. */
#include "meter.h"
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <net/if_arp.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#ifndef NFT
#define NFT "/usr/sbin/nft"
#endif
#define OWN "netdev kahaf_usage"
enum { TEXT=160*1024, SECONDS=5, ETHERNET=14 };

typedef struct { char *data; size_t size,used; bool full; } Text;

__attribute__((format(printf,2,3)))
static void add(Text *t,const char *format,...)
{
    if (t->full) return;
    va_list args;
    va_start(args,format);
    int n=vsnprintf(t->data+t->used,t->size-t->used,format,args);
    va_end(args);
    if (n<0 || (size_t)n>=t->size-t->used) t->full=true;
    else t->used+=(size_t)n;
}

/* A full buffer reports its whole size, which no caller accepts. */
static size_t finish(const Text *t) { return t->full ? t->size : t->used; }

bool meter_valid(const MeterRequest *r,size_t bytes)
{
    size_t head=offsetof(MeterRequest,rows);
    if (bytes<head || r->count>METER_MAX || bytes!=head+r->count*sizeof *r->rows ||
        r->op<METER_RESET || r->op>METER_READ || (r->op==METER_READ && r->count)) return false;
    static const unsigned char none[6];
    for (size_t i=0;i<r->count;i++) {
        const Station *s=&r->rows[i];
        if (!s->key || s->key>INT64_MAX || (s->mac[0]&1) || !memcmp(s->mac,none,6)) return false;
        for (size_t j=0;j<i;j++)
            if (r->rows[j].key==s->key || !memcmp(r->rows[j].mac,s->mac,6)) return false;
    }
    return true;
}

static void counters(Text *t,const char *verb,const Station *s)
{
    unsigned long long key=s->key;
    const unsigned char *m=s->mac;
    const char *maps[]={"up","down"};
    if (*verb=='a') for (int i=0;i<2;i++) add(t,"add counter " OWN " %c%llu\n",*maps[i],key);
    for (int i=0;i<2;i++) {
        add(t,"%s element " OWN " %s { %02x:%02x:%02x:%02x:%02x:%02x",verb,maps[i],
            m[0],m[1],m[2],m[3],m[4],m[5]);
        if (*verb=='a') add(t," : \"%c%llu\"",*maps[i],key);
        add(t," }\n");
    }
    if (*verb=='d') for (int i=0;i<2;i++) add(t,"delete counter " OWN " %c%llu\n",*maps[i],key);
}

static void addresses(Text *t,const Addresses *a)
{
    char text[INET6_ADDRSTRLEN];
    for (size_t i=0;i<a->v4;i++)
        add(t,"add element " OWN " self4 { %s }\n",inet_ntop(AF_INET,a->a4[i],text,sizeof text));
    for (size_t i=0;i<a->v6;i++)
        add(t,"add element " OWN " self6 { %s }\n",inet_ntop(AF_INET6,a->a6[i],text,sizeof text));
}

size_t meter_create(const MeterTable *next,char *out,size_t size)
{
    Text t={out,size,0,false};
    add(&t,"add table " OWN "\ndelete table " OWN "\ntable " OWN " {\n"
        "set self4 { type ipv4_addr; }\nset self6 { type ipv6_addr; }\n"
        "map up { type ether_addr : counter; }\nmap down { type ether_addr : counter; }\n"
        "chain upload {\n type filter hook ingress device \"%s\" priority 0; policy accept;\n"
        " meta pkttype != host accept\n"
        " ip daddr @self4 accept\n ip6 daddr @self6 accept\n ip6 daddr fe80::/10 accept\n"
        " meta protocol { ip, ip6 } counter name ether saddr map @up\n}\n"
        "chain download {\n type filter hook egress device \"%s\" priority 0; policy accept;\n"
        " ip saddr @self4 accept\n ip6 saddr @self6 accept\n ip6 saddr fe80::/10 accept\n"
        " meta protocol { ip, ip6 } counter name ether daddr map @down\n}\n}\n",
        next->device,next->device);
    addresses(&t,&next->self);
    for (size_t i=0;i<next->count;i++) counters(&t,"add",&next->rows[i]);
    return finish(&t);
}

static bool holds(const MeterTable *t,const Station *s)
{
    for (size_t i=0;i<t->count;i++)
        if (t->rows[i].key==s->key && !memcmp(t->rows[i].mac,s->mac,6)) return true;
    return false;
}

/* One transaction. Counters that stay are not touched. */
size_t meter_change(const MeterTable *old,const MeterTable *next,char *out,size_t size)
{
    Text t={out,size,0,false};
    if (memcmp(&old->self,&next->self,sizeof old->self)) {
        add(&t,"flush set " OWN " self4\nflush set " OWN " self6\n");
        addresses(&t,&next->self);
    }
    for (size_t i=0;i<old->count;i++)
        if (!holds(next,&old->rows[i])) counters(&t,"delete",&old->rows[i]);
    for (size_t i=0;i<next->count;i++)
        if (!holds(old,&next->rows[i])) counters(&t,"add",&next->rows[i]);
    return finish(&t);
}

static bool numeral(const char **at,uint64_t *out)
{
    const char *start=*at;
    uint64_t n=0;
    for (;**at>='0' && **at<='9';(*at)++) {
        unsigned digit=(unsigned)(**at-'0');
        if (n>((uint64_t)INT64_MAX-digit)/10) return false;
        n=n*10+digit;
    }
    *out=n;
    return *at!=start;
}

/* The signature covers handles, rules, sets and map entries, but not counter
 * values or element order. It is taken right after our own change, so any
 * later difference means that somebody else changed or replaced the table. */
bool meter_parse(char *listing,const MeterTable *table,Reading *rows,uint64_t *signature)
{
    unsigned char seen[METER_MAX]={0};
    int slot=-1,side=0;
    size_t found=0;
    uint64_t sum=0;
    for (size_t i=0;i<table->count;i++) rows[i]=(Reading){table->rows[i].key,0,0};
    for (char *line=listing,*next;line && *line;line=next) {
        next=strchr(line,'\n');
        if (next) *next++=0;
        while (*line==' ' || *line=='\t') line++;
        if (!strncmp(line,"packets ",8)) {
            uint64_t packets,bytes;
            const char *at=line+8;
            if (slot<0 || !numeral(&at,&packets) || strncmp(at," bytes ",7)) return false;
            at+=7;
            if (!numeral(&at,&bytes) || *at) return false;
            /* Egress sees the Ethernet header, ingress does not. */
            if (side && (packets>INT64_MAX/ETHERNET || bytes<packets*ETHERNET)) return false;
            if (side) rows[slot].down=bytes-packets*ETHERNET;
            else rows[slot].up=bytes;
            slot=-1;
            continue;
        }
        if (slot>=0) return false;
        if (!strncmp(line,"counter ",8) && (line[8]=='u' || line[8]=='d')) {
            uint64_t key;
            const char *at=line+9;
            if (!numeral(&at,&key) || strncmp(at," {",2)) return false;
            size_t i=0;
            while (i<table->count && table->rows[i].key!=key) i++;
            side=line[8]=='d';
            if (i==table->count || (seen[i]&(1<<side))) return false;
            seen[i]|=(unsigned char)(1<<side);
            slot=(int)i;
            found++;
        }
        for (char *part=strtok(line,",{}");part;part=strtok(NULL,",{}")) {
            uint64_t hash=14695981039346656037ULL;
            while (*part==' ' || *part=='\t') part++;
            size_t n=strlen(part);
            while (n && (part[n-1]==' ' || part[n-1]=='\t')) n--;
            if (!n) continue;
            for (size_t i=0;i<n;i++) hash=(hash^(unsigned char)part[i])*1099511628211ULL;
            sum+=hash^(hash>>29);
        }
    }
    *signature=sum;
    return found==2*table->count && slot<0;
}

bool meter_offload(char *listing)
{
    for (char *line=listing;line;line=strchr(line,'\n')) {
        line+=strspn(line,"\n \t");
        if (!strncmp(line,"flowtable ",10)) return true;
    }
    return false;
}

static int64_t elapsed(void)
{
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC,&now);
    return now.tv_sec*1000LL+now.tv_nsec/1000000;
}

/* Fixed program and arguments, no shell, no inherited environment. Input and
 * output are bounded, and the child is killed at the deadline. */
static bool run(char *const args[],const char *input,size_t length,char *out,size_t size)
{
    int in[2]={-1,-1},result[2]={-1,-1};
    if (pipe2(in,O_CLOEXEC)) return false;
    if (pipe2(result,O_CLOEXEC)) { close(in[0]); close(in[1]); return false; }
    pid_t pid=fork();
    if (!pid) {
        sigset_t none;
        sigemptyset(&none);
        int quiet=open("/dev/null",O_WRONLY|O_CLOEXEC);
        char *const env[]={"PATH=/usr/sbin:/sbin","LC_ALL=C",NULL};
        if (quiet<0 || dup2(in[0],0)<0 || dup2(result[1],1)<0 || dup2(quiet,2)<0 ||
            signal(SIGPIPE,SIG_DFL)==SIG_ERR || sigprocmask(SIG_SETMASK,&none,NULL)) _exit(126);
        execve(NFT,args,env);
        _exit(127);
    }
    close(in[0]);
    close(result[1]);
    bool ok=pid>0 && !fcntl(in[1],F_SETFL,O_NONBLOCK) && !fcntl(result[0],F_SETFL,O_NONBLOCK);
    size_t sent=0,used=0;
    int64_t limit=elapsed()+SECONDS*1000;
    for (bool reading=true;ok && reading;) {
        if (sent==length && in[1]>=0) { close(in[1]); in[1]=-1; }
        struct pollfd p[]={{result[0],POLLIN,0},{in[1],POLLOUT,0}};
        int64_t left=limit-elapsed();
        int rc=left>0 ? poll(p,2,(int)left) : 0;
        if (rc<0 && errno==EINTR) continue;
        if (rc<=0) { ok=false; break; }
        if (p[1].revents) {
            ssize_t n=write(in[1],input+sent,length-sent);
            if (n>0) sent+=(size_t)n;
            else if (errno!=EAGAIN && errno!=EINTR) ok=false;
        }
        if (p[0].revents) {
            char spare[256];
            ssize_t n=out && used+1<size ? read(result[0],out+used,size-1-used)
                                         : read(result[0],spare,sizeof spare);
            if (!n) reading=false;
            else if (n<0) ok=errno==EAGAIN || errno==EINTR;
            else if (!out || used+1>=size) ok=false; /* More than one listing can hold. */
            else used+=(size_t)n;
        }
    }
    if (in[1]>=0) close(in[1]);
    close(result[0]);
    if (pid<=0) return false;
    int status=0;
    pid_t done;
    /* Output is closed, but still never wait for the exit without a limit. */
    while (!(done=waitpid(pid,&status,WNOHANG)) || (done<0 && errno==EINTR)) {
        if (!ok || elapsed()>=limit) { kill(pid,SIGKILL); ok=false; }
        usleep(1000);
    }
    if (out) out[used]=0;
    return ok && done==pid && WIFEXITED(status) && !WEXITSTATUS(status);
}

static bool apply(const char *text,size_t length)
{
    /* "-" means /dev/stdin, which a small system may lack. */
    char *input=access("/dev/stdin",F_OK) ? "/proc/self/fd/0" : "-";
    char *const args[]={NFT,"-f",input,NULL};
    return length<TEXT && run(args,text,length,NULL,0);
}

bool meter_remove(void)
{
    /* Adding first makes the delete succeed when there is nothing to remove. */
    static const char text[]="add table " OWN "\ndelete table " OWN "\n";
    return apply(text,sizeof text-1);
}

static bool list(char *out)
{
    char *const args[]={NFT,"-a","-nn","list","table","netdev","kahaf_usage",NULL};
    return run(args,NULL,0,out,TEXT);
}

bool meter_interface(const char *name)
{
    size_t n=strlen(name);
    if (!n || n>=IFNAMSIZ || strspn(name,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ"
        "0123456789_.-")!=n || name[0]=='.' || !if_nametoindex(name)) return false;
    char port[64];
    snprintf(port,sizeof port,"/sys/class/net/%s/brport",name);
    if (!access(port,F_OK)) return false;
    int fd=socket(AF_INET,SOCK_DGRAM|SOCK_CLOEXEC,0);
    struct ifreq r={0};
    memcpy(r.ifr_name,name,n);
    bool ok=fd>=0 && !ioctl(fd,SIOCGIFHWADDR,&r) && r.ifr_hwaddr.sa_family==ARPHRD_ETHER;
    if (fd>=0) close(fd);
    return ok;
}

static int order4(const void *a,const void *b) { return memcmp(a,b,4); }
static int order16(const void *a,const void *b) { return memcmp(a,b,16); }

static bool own_addresses(Addresses *out)
{
    struct ifaddrs *all=NULL;
    memset(out,0,sizeof *out);
    if (getifaddrs(&all)) return false;
    bool ok=true;
    for (struct ifaddrs *a=all;a && ok;a=a->ifa_next) {
        if (!a->ifa_addr) continue;
        bool six=a->ifa_addr->sa_family==AF_INET6;
        if (!six && a->ifa_addr->sa_family!=AF_INET) continue;
        size_t size=six ? 16 : 4,*count=six ? &out->v6 : &out->v4,i=0;
        unsigned char *rows=six ? *out->a6 : *out->a4;
        const void *from=six ? (void *)&((struct sockaddr_in6 *)(void *)a->ifa_addr)->sin6_addr
                             : (void *)&((struct sockaddr_in *)(void *)a->ifa_addr)->sin_addr;
        while (i<*count && memcmp(rows+i*size,from,size)) i++;
        if (i<*count) continue;
        if (*count==METER_ADDRESSES) ok=false;
        else memcpy(rows+(*count)++*size,from,size);
    }
    freeifaddrs(all);
    /* Fixed order, so a comparison notices real changes only. */
    qsort(out->a4,out->v4,4,order4);
    qsort(out->a6,out->v6,16,order16);
    return ok;
}

static char listing[TEXT];
static MeterTable next;

static enum MeterResult check(MeterTable *t,Reading *rows)
{
    uint64_t signature;
    if (!t->valid || if_nametoindex(t->device)!=t->index || !list(listing) ||
        !meter_parse(listing,t,rows,&signature) || signature!=t->signature) return METER_LOST;
    return METER_OK;
}

/* A flow table lets packets skip the normal path. Whether each one still
 * passes our hooks depends on driver and hardware, so do not guess. */
static enum MeterResult path(void)
{
    char *const args[]={NFT,"-nn","list","flowtables",NULL};
    if (!run(args,NULL,0,listing,sizeof listing)) return METER_FAILED;
    return meter_offload(listing) ? METER_OFFLOAD : METER_OK;
}

static enum MeterResult install(MeterTable *t,const MeterRequest *r,Reading *rows)
{
    next=*t;
    if (r) {
        next.count=r->count;
        memcpy(next.rows,r->rows,r->count*sizeof *r->rows);
    }
    if (!next.count) {
        t->valid=false;
        t->count=0;
        return meter_remove() ? METER_OK : METER_FAILED;
    }
    if (!own_addresses(&next.self)) return METER_FAILED;
    size_t length;
    if (!t->valid) {
        if (!meter_interface(next.device)) return METER_FAILED;
        next.index=if_nametoindex(next.device);
        length=meter_create(&next,listing,sizeof listing);
    } else {
        length=meter_change(t,&next,listing,sizeof listing);
        if (!length) return METER_OK;
    }
    t->valid=false;
    if (!apply(listing,length)) return METER_FAILED;
    next.valid=false;
    if (if_nametoindex(next.device)!=next.index || !list(listing) ||
        !meter_parse(listing,&next,rows,&next.signature)) return METER_FAILED;
    next.valid=true;
    *t=next;
    return METER_OK;
}

void meter_request(MeterTable *t,const MeterRequest *r,MeterReply *reply)
{
    memset(reply,0,sizeof *reply);
    if (r->op==METER_RESET) t->valid=false;
    else if (r->op==METER_SET || t->count) {
        reply->result=check(t,reply->rows);
        if (reply->result) return;
    } else reply->result=METER_LOST;
    if (r->count && (reply->result=path())) return;
    if (r->op!=METER_READ) {
        reply->result=install(t,r,reply->rows);
        return;
    }
    if (reply->result || (reply->result=path())) return;
    reply->count=(uint32_t)t->count;
    /* Pick up a changed router address without touching the counters. */
    Reading scratch[METER_MAX];
    Addresses self;
    if (own_addresses(&self) && memcmp(&self,&t->self,sizeof self)) (void)install(t,NULL,scratch);
}
