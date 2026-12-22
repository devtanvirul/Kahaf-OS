#define _POSIX_C_SOURCE 200809L
/* The privileged side. It owns one table that lets registered devices pass:
 *   table netdev kahaf_policy
 *
 * Upload is matched by source MAC on ingress and download by destination MAC
 * on egress of the customer interface. Both are checked for every packet, so
 * a block cuts connections that already exist, in IPv4 and IPv6, and does not
 * depend on addresses, marks, conntrack or fw4.
 *
 * Always passed: anything to or from the router's own addresses (DHCP, DNS,
 * portal), broadcast and multicast, ARP and other protocols, and VLAN-tagged
 * frames, which belong to another interface. Other interfaces have no hook.
 *
 * Priority -10 runs before the collector at 0, which then never counts a
 * blocked packet. Accept ends only this chain, so fw4 still decides. */
#include "gate.h"
#include <net/if.h>
#include <string.h>
#include <time.h>

#define OWN "netdev kahaf_policy"
#ifndef GATE_VERIFY /* Shorter only in tests/policy_service.sh. */
#define GATE_VERIFY 10
#endif

bool gate_valid(const GateRequest *r,size_t bytes)
{
    size_t head=offsetof(GateRequest,rows);
    if (bytes<head || r->count>GATE_MAX || bytes!=head+r->count*sizeof *r->rows ||
        (r->op!=GATE_SET && r->op!=GATE_CHECK) || (r->op==GATE_CHECK && r->count)) return false;
    static const unsigned char none[8];
    for (size_t i=0;i<r->count;i++) {
        const Pass *p=&r->rows[i];
        if (!p->key || p->key>INT64_MAX || (p->mac[0]&1) || !memcmp(p->mac,none,6) ||
            memcmp(p->zero,none,2)) return false;
        for (size_t j=0;j<i;j++)
            if (r->rows[j].key==p->key || !memcmp(r->rows[j].mac,p->mac,6)) return false;
    }
    return true;
}

/* One transaction replaces the whole table. The kernel switches from the old
 * rules to the new ones at once, so there is no open or closed moment. */
size_t gate_create(const Gate *next,char *out,size_t size)
{
    Text t={out,size,0,false};
    nft_text(&t,"add table " OWN "\ndelete table " OWN "\ntable " OWN " {\n"
        "set self4 { type ipv4_addr; }\nset self6 { type ipv6_addr; }\n"
        "set allowed { type ether_addr; }\n"
        "chain upload {\n type filter hook ingress device \"%s\" priority -10; policy accept;\n"
        " meta pkttype != host accept\n ether type { 8021q, 8021ad } accept\n"
        " ip daddr @self4 accept\n ip6 daddr @self6 accept\n ip6 daddr fe80::/10 accept\n"
        " ether saddr @allowed accept\n meta protocol { ip, ip6 } drop\n}\n"
        "chain download {\n type filter hook egress device \"%s\" priority -10; policy accept;\n"
        " ether daddr & 01:00:00:00:00:00 == 01:00:00:00:00:00 accept\n"
        " ether type { 8021q, 8021ad } accept\n"
        " ip saddr @self4 accept\n ip6 saddr @self6 accept\n ip6 saddr fe80::/10 accept\n"
        " ether daddr @allowed accept\n meta protocol { ip, ip6 } drop\n}\n}\n",
        next->device,next->device);
    nft_text_addresses(&t,OWN,&next->self);
    for (size_t i=0;i<next->count;i++) {
        const unsigned char *m=next->rows[i].mac;
        nft_text(&t,"%s%02x:%02x:%02x:%02x:%02x:%02x",i ? "," : "add element " OWN " allowed { ",
                 m[0],m[1],m[2],m[3],m[4],m[5]);
    }
    if (next->count) nft_text(&t," }\n");
    return nft_text_size(&t);
}

static bool ends(const char *line,const char *word)
{
    const char *at=strstr(line,word);
    return at && (!at[strlen(word)] || at[strlen(word)]==' ');
}

static size_t passes(const char *line)
{
    size_t count=0;
    while (*line) {
        line+=strspn(line," \t,={}");
        size_t n=strcspn(line," \t,={}");
        if (n==17 && line[2]==':' && line[5]==':' && line[14]==':') count++;
        line+=n;
    }
    return count;
}

/* The signature covers handles, rules and set elements in any order. It is
 * taken right after our own change, so any later difference means that
 * somebody else changed or replaced the table. The kernel must also hold both
 * chains with their verdicts and every pass, or enforcement is not claimed. */
bool gate_parse(char *listing,const Gate *gate,uint64_t *signature)
{
    size_t hooks=0,drops=0,found=0;
    bool elements=false,allowed=false;
    *signature=0;
    for (char *line=listing,*next;line && *line;line=next) {
        next=strchr(line,'\n');
        if (next) *next++=0;
        line+=strspn(line," \t");
        if (!strncmp(line,"set ",4)) allowed=!strncmp(line,"set allowed ",12);
        if (!strncmp(line,"chain ",6)) allowed=false;
        if (!strncmp(line,"elements = ",11)) elements=true;
        if (allowed && elements) found+=passes(line);
        if (strchr(line,'}')) elements=false;
        if (!strncmp(line,"type filter hook ",17) && strstr(line,gate->device)) hooks++;
        if (ends(line," drop")) drops++;
        *signature+=nft_digest(line);
    }
    return hooks==2 && drops==2 && found==gate->count;
}

/* True if any chain is attached to an interface other than the given one. */
bool gate_foreign(const char *listing,const char *device)
{
    size_t n=strlen(device);
    for (const char *at=listing;(at=strstr(at," device "));) {
        at+=8;
        at+=strspn(at,"\"{ ");
        if (strncmp(at,device,n) || !strchr("\" ,;",at[n])) return true;
    }
    return false;
}

static char listing[NFT_TEXT];
static Gate next;

bool gate_remove(void) { return nft_remove(OWN); }

void gate_adopt(const Gate *gate)
{
    if (nft_list(OWN,listing) && gate_foreign(listing,gate->device)) (void)gate_remove();
}

static int64_t seconds(void)
{
    struct timespec now;
    return clock_gettime(CLOCK_MONOTONIC,&now) ? 0 : now.tv_sec;
}

/* A failure at any point leaves the previous rules in the kernel. */
static enum GateResult install(Gate *g,const GateRequest *r)
{
    next=*g;
    if (r) {
        next.count=r->count;
        memcpy(next.rows,r->rows,r->count*sizeof *r->rows);
    }
    next.valid=g->valid=false;
    if (!nft_interface(next.device) || !nft_addresses(&next.self)) return GATE_FAILED;
    next.index=if_nametoindex(next.device);
    size_t length=gate_create(&next,listing,sizeof listing);
    if (!nft_apply(listing,length) || if_nametoindex(next.device)!=next.index ||
        !nft_list(OWN,listing) || !gate_parse(listing,&next,&next.signature) ||
        !nft_path(&next.offload)) return GATE_FAILED;
    next.valid=true;
    next.listed=seconds();
    *g=next;
    return GATE_OK;
}

static enum GateResult check(Gate *g)
{
    if (!g->valid || if_nametoindex(g->device)!=g->index) return GATE_LOST;
    Addresses self;
    if (!nft_addresses(&self)) return GATE_FAILED;
    /* A new router address must stay reachable for blocked customers too. */
    if (memcmp(&self,&g->self,sizeof self)) return install(g,NULL);
    int64_t now=seconds();
    if (now-g->listed<GATE_VERIFY) return GATE_OK;
    uint64_t signature;
    if (!nft_list(OWN,listing) || !gate_parse(listing,g,&signature) ||
        signature!=g->signature) return GATE_LOST;
    if (!nft_path(&g->offload)) return GATE_FAILED;
    g->listed=now;
    return GATE_OK;
}

void gate_request(Gate *g,const GateRequest *r,GateReply *reply)
{
    reply->result=r->op==GATE_SET ? install(g,r) : check(g);
    if (reply->result) g->valid=false;
    reply->offload=g->valid && g->offload;
}
