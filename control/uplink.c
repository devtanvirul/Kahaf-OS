#define _GNU_SOURCE
/* How the router gets its internet connection. Only the one interface that
 * main.uplink names, and only DHCP, PPPoE or a fixed IPv4 address. guard.c
 * keeps the way back. VLAN, MAC address, IPv6 and MTU are left as they are. */
#include "uplink.h"
#include "control.h"
#include "guard.h"
#include "lookup.h"
#include "tool.h"
#include <arpa/inet.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#ifndef UBUS_TOOL
#define UBUS_TOOL "/bin/ubus"
#endif

typedef struct {
    char section[64],user[UPLINK_TEXT+1];
    unsigned char proto;
    uint32_t address,gateway,dns[2];
    unsigned prefix;
    bool secret,otherDns,longUser;
} Uplink;

static const char *const protos[]={"","dhcp","pppoe","static"};

static uint32_t word32(const unsigned char *p)
{
    return (uint32_t)p[0]<<24|(uint32_t)p[1]<<16|(uint32_t)p[2]<<8|p[3];
}

static void put32(unsigned char *p,uint32_t v)
{
    for (int i=0;i<4;i++) p[i]=(unsigned char)(v>>(24-8*i));
}

static bool parse(const char *s,uint32_t *out)
{
    struct in_addr a;
    if (inet_pton(AF_INET,s,&a)!=1) return false;
    *out=ntohl(a.s_addr);
    return true;
}

/* A list has one quoted value after the other. An option can hold several
 * servers with spaces between them. */
static void servers(const char *text,Uplink *u)
{
    char key[96];
    int length=snprintf(key,sizeof key,"\nnetwork.%s.dns=",u->section),n=0;
    const char *p=strstr(text,key);
    if (!p) return;
    for (p+=length;*p && *p!='\n';) {
        char one[64];
        size_t size=strcspn(p," '\n");
        if (!size) { p++; continue; }
        snprintf(one,sizeof one,"%.*s",(int)(size<sizeof one ? size : sizeof one-1),p);
        if (n==2 || !parse(one,&u->dns[n])) u->otherDns=true;
        else n++;
        p+=size;
    }
}

/* The named interface, unless customers or management use the same device. */
static bool find(Uplink *u,char text[2048])
{
    char name[64],device[64],other[64],value[64],secret[256];
    memset(u,0,sizeof *u);
    get("kahaf.main.uplink",name);
    if (!word(name)) return false;
    int i=0;
    while (i<SECTIONS && show("network","interface",i,text,2048,u->section) && strcmp(u->section,name)) i++;
    if (i==SECTIONS || strcmp(u->section,name) ||
        !option(text,"network",name,"device",device,sizeof device)) return false;
    static const char *const users[]={"kahaf.main.customer","kahaf.main.management"};
    for (int k=0;k<2;k++) {
        get(users[k],other);
        if (!other[0] || !strcmp(other,device)) return false;
    }
    option(text,"network",name,"proto",value,sizeof value);
    for (unsigned char k=UPLINK_DHCP;k<=UPLINK_STATIC;k++) if (!strcmp(value,protos[k])) u->proto=k;
    u->longUser=!option(text,"network",name,"username",u->user,sizeof u->user) && strstr(text,".username=");
    u->secret=option(text,"network",name,"password",secret,sizeof secret) && secret[0];
    explicit_bzero(secret,sizeof secret);
    if (u->proto==UPLINK_STATIC) {
        if (!subnet(text,name,&u->address,&u->prefix)) u->address=u->prefix=0;
        if (option(text,"network",name,"gateway",value,sizeof value)) parse(value,&u->gateway);
    }
    servers(text,u);
    return true;
}

static bool host(uint32_t a)
{
    return a>>24 && a>>24!=127 && a>>24<224;
}

/* Another interface of this router must not use the same addresses. */
static bool overlaps(const Uplink *u)
{
    char text[2048],section[64];
    uint32_t a;
    unsigned prefix;
    for (int i=0;i<SECTIONS && show("network","interface",i,text,sizeof text,section);i++) {
        if (!strcmp(section,u->section) || !subnet(text,section,&a,&prefix)) continue;
        unsigned shared=prefix<u->prefix ? prefix : u->prefix;
        if (!shared || !((a^u->address)>>(32-shared))) return true;
    }
    return false;
}

static bool applied(const void *wanted)
{
    const Uplink *a=wanted;
    char text[2048];
    Uplink b;
    bool found=find(&b,text);
    explicit_bzero(text,sizeof text);
    return found && a->proto==b.proto && a->address==b.address && a->prefix==b.prefix && a->gateway==b.gateway &&
        a->dns[0]==b.dns[0] && a->dns[1]==b.dns[1] && !b.otherDns &&
        (a->proto!=UPLINK_PPPOE || (!strcmp(a->user,b.user) && b.secret));
}

static bool plain(const unsigned char *s,size_t n)
{
    for (size_t i=0;i<n;i++) if (s[i]<0x20 || s[i]>0x7e || s[i]=='\'') return false;
    return true;
}

static const char *dotted(uint32_t a,char out[16])
{
    snprintf(out,16,"%u.%u.%u.%u",a>>24,a>>16&255,a>>8&255,a&255);
    return out;
}

static enum WifiResult change(const unsigned char *in)
{
    char text[2048],ip[16],script[1536];
    unsigned char now[8];
    Uplink u;
    if (!find(&u,text)) return WIFI_STALE;
    size_t userSize=in[27],secretSize=in[28+UPLINK_TEXT];
    const unsigned char *user=in+28,*secret=in+29+UPLINK_TEXT;
    Uplink want=u;
    want.proto=in[9];
    want.address=word32(in+10);
    want.prefix=in[14];
    want.gateway=word32(in+15);
    want.dns[0]=word32(in+19);
    want.dns[1]=word32(in+23);
    if (!u.proto || want.proto<UPLINK_DHCP || want.proto>UPLINK_STATIC || userSize>UPLINK_TEXT ||
        secretSize>UPLINK_TEXT || !plain(user,userSize) || !plain(secret,secretSize) ||
        (want.dns[0] && !host(want.dns[0])) || (want.dns[1] && (!want.dns[0] || !host(want.dns[1]))) ||
        (want.proto==UPLINK_PPPOE ? !userSize : userSize || secretSize)) return WIFI_REFUSED;
    if (want.proto==UPLINK_STATIC) {
        if (want.prefix<8 || want.prefix>30 || !host(want.address) || !host(want.gateway) || !want.dns[0]) return WIFI_REFUSED;
        uint32_t rest=0xffffffffU>>want.prefix,own=want.address&rest,far=want.gateway&rest;
        if ((want.address^want.gateway)&~rest || !own || own==rest || !far || far==rest || own==far ||
            overlaps(&want)) return WIFI_REFUSED;
    } else if (want.address || want.prefix || want.gateway) return WIFI_REFUSED;
    if (guard_busy(GUARD_NETWORK)) return WIFI_WAITING;
    if (!guard_revision(GUARD_NETWORK,now) || memcmp(now,in+1,8)) return WIFI_STALE;
    if (want.proto==UPLINK_PPPOE && !secretSize && !u.secret) return WIFI_NEEDS_KEY;
    memcpy(want.user,user,userSize);
    want.user[userSize]=0;
    size_t n=(size_t)snprintf(script,sizeof script,"set network.%s.proto='%s'\n",u.section,protos[want.proto]);
#define ADD(...) n+=(size_t)snprintf(script+n,sizeof script-n,__VA_ARGS__)
    static const char *const old[]={"ipaddr","netmask","gateway","broadcast","dns","peerdns"};
    for (size_t i=0;i<sizeof old/sizeof *old;i++) {
        char key[128];
        snprintf(key,sizeof key,"\nnetwork.%s.%s=",u.section,old[i]);
        if (strstr(text,key)) ADD("delete network.%s.%s\n",u.section,old[i]);
    }
    if (want.proto==UPLINK_STATIC) {
        ADD("set network.%s.ipaddr='%s'\n",u.section,dotted(want.address,ip));
        ADD("set network.%s.netmask='%s'\n",u.section,dotted(~(0xffffffffU>>want.prefix),ip));
        ADD("set network.%s.gateway='%s'\n",u.section,dotted(want.gateway,ip));
    }
    if (want.proto==UPLINK_PPPOE) {
        ADD("set network.%s.username='%s'\n",u.section,want.user);
        if (secretSize) ADD("set network.%s.password='%.*s'\n",u.section,(int)secretSize,secret);
    }
    if (want.dns[0] && want.proto!=UPLINK_STATIC) ADD("set network.%s.peerdns='0'\n",u.section);
    for (int i=0;i<2;i++) if (want.dns[i]) ADD("add_list network.%s.dns='%s'\n",u.section,dotted(want.dns[i],ip));
    ADD("commit network\n");
#undef ADD
    bool ok=n<sizeof script && guard_change(GUARD_NETWORK,script,applied,&want);
    explicit_bzero(script,sizeof script);
    explicit_bzero(text,sizeof text);
    return ok ? WIFI_OK : WIFI_FAILED;
}

/* What netifd says now. An address does not prove that the internet works. */
static void online(const char *section,unsigned char *out)
{
    char object[96],text[4096],address[16];
    uint32_t a;
    snprintf(object,sizeof object,"network.interface.%s",section);
    char *const args[]={UBUS_TOOL,"-S","call",object,"status",NULL};
    if (!run(args,NULL,text,sizeof text)) return;
    out[29]|=UPLINK_KNOWN;
    static const char key[]="\"ipv4-address\":[{\"address\":\"";
    const char *p=strstr(text,key);
    if (!strstr(text,"\"up\":true") || !p) return;
    snprintf(address,sizeof address,"%.*s",(int)strcspn(p+sizeof key-1,"\""),p+sizeof key-1);
    if (!parse(address,&a)) return;
    out[29]|=UPLINK_UP;
    put32(out+30,a);
}

void uplink_request(const unsigned char *in,unsigned char *out)
{
    char text[2048];
    Uplink u;
    enum WifiResult result=WIFI_OK;
    int left;
    bool ours=guard_pending(&left)==GUARD_NETWORK;
    if (in[0]==UPLINK_SET) result=change(in);
    else if (in[0]==UPLINK_KEEP) result=!ours ? WIFI_NOTHING : guard_keep() ? WIFI_OK : WIFI_FAILED;
    else if (in[0]==UPLINK_UNDO) result=!ours ? WIFI_NOTHING : guard_undo() ? WIFI_OK : WIFI_FAILED;
    if (in[0]!=UPLINK_READ) fprintf(stderr,"kahaf-control: internet request %u: result %d\n",in[0],result);
    bool found=find(&u,text);
    explicit_bzero(text,sizeof text);
    out[1]=(unsigned char)(found || result ? result : WIFI_ABSENT);
    if (guard_pending(&left)==GUARD_NETWORK) out[3]=(unsigned char)left;
    if (!found) return;
    if (!guard_revision(GUARD_NETWORK,out+4) && result==WIFI_OK) out[1]=WIFI_FAILED;
    out[2]=u.proto;
    put32(out+12,u.address);
    out[16]=(unsigned char)u.prefix;
    put32(out+17,u.gateway);
    put32(out+21,u.dns[0]);
    put32(out+25,u.dns[1]);
    out[29]=(unsigned char)((u.secret ? UPLINK_HAS_SECRET : 0)|(u.otherDns ? UPLINK_OTHER_DNS : 0)|
        (u.longUser ? UPLINK_LONG_USER : 0));
    online(u.section,out);
    out[34]=(unsigned char)strlen(u.user);
    memcpy(out+35,u.user,out[34]);
}
