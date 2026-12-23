#define _GNU_SOURCE
/* One Wi-Fi for visitors, with internet and nothing else: no router pages, no
 * customer or personal network. It is never billed. Every section that it
 * needs has a name of its own, and nothing else is touched. The four files
 * change together or not at all (guard.c). */
#include "guest.h"
#include "control.h"
#include "guard.h"
#include "lookup.h"
#include "tool.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#ifndef ROUTES
#define ROUTES "/proc/net/route"
#endif
#define NAME "kahaf_guest"
#define DEVICE "br-kguest"
#define ALL (GUARD_NETWORK|GUARD_FIREWALL|GUARD_DHCP|GUARD_WIRELESS)
enum { RADIOS=2 };

typedef struct { char section[64],band; bool on; } Radio;
typedef struct {
    Radio radio[RADIOS];
    int radios;
    bool exists,on,key,foreign;
    char name[33];
    uint32_t address; /* 0 while there is none */
} Guest;
typedef struct { const char *name; uint32_t address; bool on; } Wanted;

/* All options of one section, or nothing. */
static bool section(const char *key,char text[2048])
{
    char *const args[]={UCI,"-q","-X","show",(char *)key,NULL};
    if (run(args,NULL,text,2048)) return true;
    text[0]=0;
    return false;
}

/* The first radio of each band. */
static void find_radios(Guest *g)
{
    char text[2048],value[64],name[64];
    for (int i=0;i<SECTIONS && g->radios<RADIOS && show("wireless","wifi-device",i,text,sizeof text,name);i++) {
        if (!option(text,"wireless",name,"band",value,sizeof value) || (strcmp(value,"2g") && strcmp(value,"5g")) ||
            (g->radios && g->radio[0].band==value[0])) continue;
        Radio *r=&g->radio[g->radios++];
        strcpy(r->section,name);
        r->band=value[0];
        r->on=!option(text,"wireless",name,"disabled",value,sizeof value) || strcmp(value,"1");
    }
}

static bool equals(const char *text,const char *config,const char *name,const char *key,const char *wanted)
{
    char value[64];
    return option(text,config,name,key,value,sizeof value) && !strcmp(value,wanted);
}

static void look(Guest *g)
{
    char text[2048],key[96],value[64],ssid[33];
    unsigned prefix;
    memset(g,0,sizeof *g);
    find_radios(g);
    if (section("network." NAME,text)) {
        g->exists=true;
        if (!equals(text,"network",NAME,"device",DEVICE) || !subnet(text,NAME,&g->address,&prefix) || prefix!=24)
            g->foreign=true;
    }
    bool every=g->radios>0;
    for (int i=0;i<g->radios;i++) {
        char name[32];
        snprintf(name,sizeof name,NAME "%c",g->radio[i].band);
        snprintf(key,sizeof key,"wireless.%s",name);
        if (!section(key,text)) { every=false; continue; }
        if (!equals(text,"wireless",name,"network",NAME)) g->foreign=true;
        g->on|=!equals(text,"wireless",name,"disabled","1");
        every&=option(text,"wireless",name,"key",value,sizeof value) && strlen(value)>=8;
        if (option(text,"wireless",name,"ssid",ssid,sizeof ssid) && !g->name[0]) strcpy(g->name,ssid);
    }
    g->key=every;
    explicit_bzero(text,sizeof text);
    explicit_bzero(value,sizeof value);
}

/* The rules lead to the zone with this name. */
static bool outside(void)
{
    char text[2048],name[64];
    for (int i=0;i<SECTIONS && show("firewall","zone",i,text,sizeof text,name);i++)
        if (equals(text,"firewall",name,"name","wan")) return true;
    return false;
}

/* A subnet that neither the configuration nor a present route uses. */
static uint32_t vacant(void)
{
    char text[2048],name[64],line[256];
    uint32_t from[SECTIONS+128],mask[SECTIONS+128];
    int used=0;
    unsigned prefix;
    for (int i=0;i<SECTIONS && show("network","interface",i,text,sizeof text,name);i++)
        if (subnet(text,name,&from[used],&prefix) && prefix) mask[used++]=0xffffffffU<<(32-prefix);
    FILE *f=fopen(ROUTES,"re");
    if (!f) return 0;
    while (used<SECTIONS+128 && fgets(line,sizeof line,f)) {
        unsigned to,net;
        if (sscanf(line,"%*s %x %*x %*x %*d %*d %*d %x",&to,&net)!=2 || !net) continue;
        from[used]=__builtin_bswap32(to);
        mask[used++]=__builtin_bswap32(net);
    }
    fclose(f);
    if (used==SECTIONS+128) return 0;
    for (uint32_t net=10U<<24|77U<<16;net<(10U<<24|78U<<16);net+=256) {
        bool taken=false;
        for (int i=0;i<used;i++) taken|=!((net^from[i])&mask[i]&0xffffff00U);
        if (!taken) return net+1;
    }
    return 0;
}

static bool applied(const void *wanted)
{
    static const char *const no[]={"input","forward"};
    const Wanted *want=wanted;
    char text[2048],value[64];
    Guest g;
    look(&g);
    if (!g.exists || g.foreign || !g.key || g.on!=want->on || g.address!=want->address || strcmp(g.name,want->name) ||
        !section("firewall." NAME,text) || !equals(text,"firewall",NAME,"device",DEVICE)) return false;
    for (int i=0;i<2;i++) if (!equals(text,"firewall",NAME,no[i],"REJECT")) return false;
    return section("firewall." NAME "_wan",text) && equals(text,"firewall",NAME "_wan","dest","wan") &&
        section("dhcp." NAME,text) && option(text,"dhcp",NAME,"interface",value,sizeof value) && !strcmp(value,NAME);
}

/* The value goes between single quotes, so it must not hold one. */
static bool plain(const unsigned char *s,size_t n,bool ascii)
{
    for (size_t i=0;i<n;i++)
        if (s[i]<0x20 || s[i]==0x7f || s[i]=='\'' || (ascii && s[i]>0x7e)) return false;
    return true;
}

static enum WifiResult change(const unsigned char *in)
{
    /* A visitor can ask the router for an address and for names. */
    static const char fixed[]=
        "set network." NAME "_dev=device\nset network." NAME "_dev.name='" DEVICE "'\n"
        "set network." NAME "_dev.type='bridge'\n"
        "set network." NAME "=interface\nset network." NAME ".device='" DEVICE "'\n"
        "set network." NAME ".proto='static'\nset network." NAME ".netmask='255.255.255.0'\n"
        "set firewall." NAME "=zone\nset firewall." NAME ".name='kguest'\n"
        "set firewall." NAME ".device='" DEVICE "'\nset firewall." NAME ".input='REJECT'\n"
        "set firewall." NAME ".output='ACCEPT'\nset firewall." NAME ".forward='REJECT'\n"
        "set firewall." NAME "_wan=forwarding\nset firewall." NAME "_wan.src='kguest'\n"
        "set firewall." NAME "_wan.dest='wan'\n"
        "set firewall." NAME "_dhcp=rule\nset firewall." NAME "_dhcp.name='Guest-DHCP'\n"
        "set firewall." NAME "_dhcp.src='kguest'\nset firewall." NAME "_dhcp.proto='udp'\n"
        "set firewall." NAME "_dhcp.family='ipv4'\nset firewall." NAME "_dhcp.dest_port='67'\n"
        "set firewall." NAME "_dhcp.target='ACCEPT'\n"
        "set firewall." NAME "_dns=rule\nset firewall." NAME "_dns.name='Guest-DNS'\n"
        "set firewall." NAME "_dns.src='kguest'\nset firewall." NAME "_dns.proto='tcp udp'\n"
        "set firewall." NAME "_dns.dest_port='53'\nset firewall." NAME "_dns.target='ACCEPT'\n"
        "set dhcp." NAME "=dhcp\nset dhcp." NAME ".interface='" NAME "'\nset dhcp." NAME ".start='10'\n"
        "set dhcp." NAME ".limit='240'\nset dhcp." NAME ".leasetime='2h'\n";
    char script[4096],name[33];
    unsigned char now[8];
    Guest g;
    size_t nameSize=in[10],keySize=in[43];
    const unsigned char *key=in+44;
    if (in[9]>1 || !nameSize || nameSize>32 || keySize>63 || (keySize && keySize<8) ||
        !plain(in+11,nameSize,false) || !plain(key,keySize,true)) return WIFI_REFUSED;
    memcpy(name,in+11,nameSize);
    name[nameSize]=0;
    look(&g);
    if (g.foreign || !g.radios || !outside()) return WIFI_REFUSED;
    if (!keySize && !g.key) return WIFI_NEEDS_KEY;
    if (guard_busy(ALL)) return WIFI_WAITING;
    if (!guard_revision(ALL,now) || memcmp(now,in+1,8)) return WIFI_STALE;
    uint32_t a=g.exists ? g.address : vacant();
    if (!a) return WIFI_FAILED;
    size_t n=(size_t)snprintf(script,sizeof script,"%sset network." NAME ".ipaddr='%u.%u.%u.%u'\n",
        fixed,a>>24,a>>16&255,a>>8&255,a&255);
    for (int i=0;i<g.radios;i++) {
        char s[32];
        snprintf(s,sizeof s,"wireless." NAME "%c",g.radio[i].band);
        n+=(size_t)snprintf(script+n,sizeof script-n,"set %s=wifi-iface\nset %s.device='%s'\nset %s.mode='ap'\n"
            "set %s.network='" NAME "'\nset %s.ssid='%s'\nset %s.encryption='sae-mixed'\nset %s.isolate='1'\n"
            "set %s.disabled='%d'\n",s,s,g.radio[i].section,s,s,s,name,s,s,s,!in[9]);
        if (keySize && n<sizeof script)
            n+=(size_t)snprintf(script+n,sizeof script-n,"set %s.key='%.*s'\n",s,(int)keySize,key);
        if (n>=sizeof script) return WIFI_FAILED;
    }
    n+=(size_t)snprintf(script+n,sizeof script-n,"commit network\ncommit firewall\ncommit dhcp\ncommit wireless\n");
    Wanted want={name,a,in[9]};
    bool ok=n<sizeof script && guard_change(ALL,script,applied,&want);
    explicit_bzero(script,sizeof script);
    return ok ? WIFI_OK : WIFI_FAILED;
}

void guest_request(const unsigned char *in,unsigned char *out)
{
    Guest g;
    enum WifiResult result=WIFI_OK;
    int left;
    bool ours=guard_pending(&left)==ALL;
    if (in[0]==GUEST_SET) result=change(in);
    else if (in[0]==GUEST_KEEP) result=!ours ? WIFI_NOTHING : guard_keep() ? WIFI_OK : WIFI_FAILED;
    else if (in[0]==GUEST_UNDO) result=!ours ? WIFI_NOTHING : guard_undo() ? WIFI_OK : WIFI_FAILED;
    if (in[0]!=GUEST_READ) fprintf(stderr,"kahaf-control: guest request %u: result %d\n",in[0],result);
    look(&g);
    out[1]=(unsigned char)result;
    if (guard_pending(&left)==ALL) out[2]=(unsigned char)left;
    if (!guard_revision(ALL,out+3) && result==WIFI_OK) out[1]=WIFI_FAILED;
    out[11]=(unsigned char)((g.on ? GUEST_ON : 0)|(g.key ? GUEST_HAS_KEY : 0)|(g.foreign ? GUEST_FOREIGN : 0)|
        (outside() ? 0 : GUEST_NO_WAN));
    for (int i=0;i<g.radios;i++)
        out[12]|=(unsigned char)((g.radio[i].band=='2' ? GUEST_2GHZ : GUEST_5GHZ)<<(g.radio[i].on ? 0 : 2));
    for (int i=0;i<4;i++) out[13+i]=(unsigned char)(g.address>>(24-8*i));
    out[17]=(unsigned char)strlen(g.name);
    memcpy(out+18,g.name,out[17]);
}
