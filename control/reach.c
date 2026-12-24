#define _GNU_SOURCE
/* The pages of customer routers from outside, through the owner's own ZeroTier
 * network. One firewall rule with a name of its own: web ports only, from that
 * network to the customers and never back. Customer routers see this router as
 * the visitor (masq), so they answer without a route of their own, and also
 * while their plan is over. Off until the owner turns it on. */
#include "reach.h"
#include "control.h"
#include "guard.h"
#include "lookup.h"
#include "tool.h"
#include <arpa/inet.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define RULE "kahaf_remote_customers"
#define TUNNEL_ZONE "kremote"
#define PORTS "80 443 8080 8443"

typedef struct {
    bool on,rule;
    unsigned char missing,prefix;
    char section[64],zone[64]; /* The firewall zone of the customers. */
    uint32_t network,via;
} Reach;

/* The one zone that covers the customer network and nothing else. */
static bool customers(Reach *r)
{
    char text[2048],name[64],value[64],logical[ZONES][64],device[64];
    int n=zones(logical),found=0;
    unsigned prefix=0;
    get("kahaf.main.customer",device);
    if (n!=1) return false;
    for (int i=0;i<SECTIONS && show("firewall","zone",i,text,sizeof text,name);i++) {
        if (!(equals(text,"firewall",name,"network",logical[0]) || equals(text,"firewall",name,"device",device))) continue;
        if (!option(text,"firewall",name,"name",value,sizeof value) || !word(value) ||
            !strcmp(value,"wan") || !strcmp(value,TUNNEL_ZONE)) return false;
        strcpy(r->section,name);
        strcpy(r->zone,value);
        found++;
    }
    snprintf(value,sizeof value,"network.%.50s",logical[0]);
    if (found!=1 || !section(value,text) || !subnet(text,logical[0],&r->network,&prefix) || prefix<9 || prefix>30) return false;
    /* One bit larger than the network. A phone on the customer Wi-Fi then
     * prefers its direct way, as the manual of ZeroTier advises. */
    r->prefix=(unsigned char)(prefix-1);
    r->network&=0xffffffffU<<(32-r->prefix);
    return true;
}

/* The zone has to be as the LuCI page wrote it. */
static bool tunnel(Reach *r)
{
    char text[2048],value[64];
    struct in_addr a;
    get("kahaf.main.remote",value);
    if (strcmp(value,"1")) return false;
    get("kahaf.main.remote_address",value);
    if (inet_pton(AF_INET,value,&a)!=1) return false;
    r->via=ntohl(a.s_addr);
    return section("firewall.kahaf_remote",text) && equals(text,"firewall","kahaf_remote","name",TUNNEL_ZONE) &&
        equals(text,"firewall","kahaf_remote","input","REJECT") && equals(text,"firewall","kahaf_remote","forward","REJECT");
}

static void look(Reach *r)
{
    char text[2048];
    memset(r,0,sizeof *r);
    r->rule=section("firewall." RULE,text);
    r->on=r->rule && equals(text,"firewall",RULE,"target","ACCEPT");
    r->missing=!tunnel(r) ? REACH_NO_TUNNEL : !customers(r) ? REACH_NO_ZONE : 0;
}

static bool applied(const void *wanted)
{
    const Reach *want=wanted;
    char text[2048],key[96];
    if (!want->on) return !section("firewall." RULE,text);
    if (!section("firewall." RULE,text) || !equals(text,"firewall",RULE,"src",TUNNEL_ZONE) ||
        !equals(text,"firewall",RULE,"dest",want->zone) || !equals(text,"firewall",RULE,"proto","tcp") ||
        !equals(text,"firewall",RULE,"dest_port",PORTS) || !equals(text,"firewall",RULE,"target","ACCEPT")) return false;
    snprintf(key,sizeof key,"firewall.%s",want->section);
    return section(key,text) && equals(text,"firewall",want->section,"masq","1");
}

static enum WifiResult change(bool on,bool seen)
{
    char script[1024];
    Reach r;
    look(&r);
    if (r.on!=seen) return WIFI_STALE;
    if (on==r.on) return WIFI_OK;
    if (on && r.missing) return WIFI_REFUSED;
    if (guard_busy(GUARD_FIREWALL)) return WIFI_WAITING;
    size_t n=(size_t)snprintf(script,sizeof script,"%s",r.rule ? "delete firewall." RULE "\n" : "");
    if (on) n+=(size_t)snprintf(script+n,sizeof script-n,
        "set firewall." RULE "=rule\nset firewall." RULE ".name='Kahaf-Customers-ZeroTier'\n"
        "set firewall." RULE ".src='" TUNNEL_ZONE "'\nset firewall." RULE ".dest='%s'\n"
        "set firewall." RULE ".proto='tcp'\nset firewall." RULE ".family='ipv4'\n"
        "set firewall." RULE ".dest_port='" PORTS "'\nset firewall." RULE ".target='ACCEPT'\n"
        "set firewall.%s.masq='1'\n",r.zone,r.section);
    n+=(size_t)snprintf(script+n,sizeof script-n,"commit firewall\n");
    r.on=on;
    /* Nothing here can lock the owner out, so there is no question afterwards.
     * The way back is only for a step that fails. */
    return n<sizeof script && guard_change(GUARD_FIREWALL,script,applied,&r) && guard_keep() ? WIFI_OK : WIFI_FAILED;
}

void reach_request(const unsigned char *in,unsigned char *out)
{
    Reach r;
    enum WifiResult result=WIFI_OK;
    if (in[0]==REACH_SET) {
        result=in[1]>1 || in[2]>1 ? WIFI_REFUSED : change(in[1],in[2]);
        fprintf(stderr,"kahaf-control: customer routers from outside %s: result %d\n",in[1] ? "on" : "off",result);
    }
    look(&r);
    out[1]=(unsigned char)result;
    out[2]=r.on;
    out[3]=r.missing;
    if (r.missing) return;
    for (int i=0;i<4;i++) {
        out[4+i]=(unsigned char)(r.network>>(24-8*i));
        out[9+i]=(unsigned char)(r.via>>(24-8*i));
    }
    out[8]=r.prefix;
}
