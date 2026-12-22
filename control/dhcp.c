#define _GNU_SOURCE
/* Address assignment on the customer interface, and nowhere else. guard.c
 * keeps the way back. The router address itself is only read. */
#include "dhcp.h"
#include "control.h"
#include "guard.h"
#include "lookup.h"
#include "tool.h"
#include <arpa/inet.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    char section[64];
    unsigned char address[4];
    unsigned prefix,start,limit,minutes; /* zero minutes: another form */
    bool enabled,blocked;
} Pool;
typedef struct { Pool pool; int count,index; } Wanted;

/* Digits only, up to a limit. */
static bool number(const char *s,size_t digits,unsigned max,unsigned *out)
{
    if (!digits || digits>6 || strspn(s,"0123456789")<digits) return false;
    unsigned long v=0;
    for (size_t i=0;i<digits;i++) v=v*10+(unsigned long)(s[i]-'0');
    *out=(unsigned)v;
    return v<=max;
}

/* Address with /prefix, or address and a separate netmask. */
static bool subnet(const char *zone,Pool *p)
{
    char key[96],address[64],mask[64];
    struct in_addr a,m;
    snprintf(key,sizeof key,"network.%.63s.ipaddr",zone);
    get(key,address);
    char *slash=strchr(address,'/');
    if (slash) {
        *slash++=0;
        if (!number(slash,strlen(slash),32,&p->prefix)) return false;
    } else {
        snprintf(key,sizeof key,"network.%.63s.netmask",zone);
        get(key,mask);
        if (inet_pton(AF_INET,mask,&m)!=1) return false;
        uint32_t bits=ntohl(m.s_addr);
        for (p->prefix=0;p->prefix<32 && bits&0x80000000U;bits<<=1) p->prefix++;
        if (bits) return false;
    }
    if (p->prefix<16 || p->prefix>29 || inet_pton(AF_INET,address,&a)!=1) return false;
    memcpy(p->address,&a,4);
    return true;
}

static unsigned lease(const char *s)
{
    size_t digits=strspn(s,"0123456789");
    unsigned n,seconds=!strcmp(s+digits,"h") ? 3600 : !strcmp(s+digits,"m") ? 60 : !strcmp(s+digits,"d") ? 86400 :
        !s[digits] ? 1 : 0;
    if (!seconds || !number(s,digits,999999,&n)) return 0;
    uint64_t all=(uint64_t)n*seconds;
    return all%60 || all/60>65535 ? 0 : (unsigned)(all/60);
}

static int pools(Pool out[ZONES])
{
    char zone[ZONES][64],text[2048],value[64];
    int found=zones(zone),n=0;
    for (int i=0;found && i<SECTIONS && n<ZONES;i++) {
        Pool *p=&out[n];
        memset(p,0,sizeof *p);
        if (!show("dhcp","dhcp",i,text,sizeof text,p->section)) break;
        int z=0;
        if (!option(text,"dhcp",p->section,"interface",value,sizeof value)) continue;
        while (z<found && strcmp(value,zone[z])) z++;
        if (z==found || !subnet(zone[z],p)) continue;
        /* What dnsmasq uses when the option is missing. */
        if (!option(text,"dhcp",p->section,"start",value,sizeof value)) strcpy(value,"100");
        if (!number(value,strlen(value),65535,&p->start)) continue;
        if (!option(text,"dhcp",p->section,"limit",value,sizeof value)) strcpy(value,"150");
        if (!number(value,strlen(value),65535,&p->limit)) continue;
        if (!option(text,"dhcp",p->section,"leasetime",value,sizeof value)) strcpy(value,"12h");
        p->minutes=lease(value);
        p->blocked=option(text,"dhcp",p->section,"dhcpv4",value,sizeof value) && !strcmp(value,"disabled");
        p->enabled=!p->blocked && (!option(text,"dhcp",p->section,"ignore",value,sizeof value) || !strcmp(value,"0"));
        n++;
    }
    return n;
}

/* The name of an anonymous section follows its options, so compare by position. */
static bool applied(const void *wanted)
{
    const Wanted *want=wanted;
    const Pool *a=&want->pool;
    Pool list[ZONES];
    if (pools(list)!=want->count) return false;
    const Pool *b=&list[want->index];
    return a->start==b->start && a->limit==b->limit && a->minutes==b->minutes &&
        a->enabled==b->enabled;
}

static unsigned word16(const unsigned char *p) { return (unsigned)p[0]<<8|p[1]; }
static void put16(unsigned char *p,unsigned v) { p[0]=(unsigned char)(v>>8); p[1]=(unsigned char)v; }

static enum WifiResult change(const unsigned char *in)
{
    Pool list[ZONES];
    unsigned char now[8];
    int count=pools(list),i=in[1];
    unsigned start=word16(in+11),limit=word16(in+13),minutes=word16(in+15);
    if (i>=count) return WIFI_STALE;
    const Pool *p=&list[i];
    /* First and last address of the subnet are never handed out. */
    unsigned last=(1U<<(32-p->prefix))-2;
    if (in[10]>1 || !start || !limit || start+limit>last || minutes>10080 || (minutes ? minutes<5 : p->minutes!=0))
        return WIFI_REFUSED;
    if (guard_busy(GUARD_DHCP)) return WIFI_WAITING;
    if (!guard_revision(GUARD_DHCP,now) || memcmp(now,in+2,8)) return WIFI_STALE;
    char script[768];
    int n=snprintf(script,sizeof script,"set dhcp.%s.start='%u'\nset dhcp.%s.limit='%u'\nset dhcp.%s.ignore='%d'\n",
        p->section,start,p->section,limit,p->section,!in[10]);
    if (minutes) n+=snprintf(script+n,sizeof script-(size_t)n,"set dhcp.%s.leasetime='%um'\n",p->section,minutes);
    if (in[10] && p->blocked) n+=snprintf(script+n,sizeof script-(size_t)n,"set dhcp.%s.dhcpv4='server'\n",p->section);
    snprintf(script+n,sizeof script-(size_t)n,"commit dhcp\n");
    Wanted want={*p,count,i};
    want.pool.start=start;
    want.pool.limit=limit;
    want.pool.minutes=minutes;
    want.pool.enabled=in[10];
    return guard_change(GUARD_DHCP,script,applied,&want) ? WIFI_OK : WIFI_FAILED;
}

void dhcp_request(const unsigned char *in,unsigned char *out)
{
    Pool list[ZONES];
    enum WifiResult result=WIFI_OK;
    int left;
    bool ours=guard_pending(&left)==GUARD_DHCP;
    if (in[0]==DHCP_SET) result=change(in);
    else if (in[0]==DHCP_KEEP) result=!ours ? WIFI_NOTHING : guard_keep() ? WIFI_OK : WIFI_FAILED;
    else if (in[0]==DHCP_UNDO) result=!ours ? WIFI_NOTHING : guard_undo() ? WIFI_OK : WIFI_FAILED;
    if (in[0]!=DHCP_READ) fprintf(stderr,"kahaf-control: DHCP request %u: result %d\n",in[0],result);
    int count=pools(list),i=in[1];
    out[1]=(unsigned char)result;
    out[2]=(unsigned char)count;
    out[3]=in[1];
    if (guard_pending(&left)==GUARD_DHCP) out[4]=(unsigned char)left;
    if (!guard_revision(GUARD_DHCP,out+5) && result==WIFI_OK) out[1]=WIFI_FAILED;
    if (i>=count) return;
    out[13]=list[i].enabled;
    put16(out+14,list[i].start);
    put16(out+16,list[i].limit);
    put16(out+18,list[i].minutes);
    memcpy(out+20,list[i].address,4);
    out[24]=(unsigned char)list[i].prefix;
}
