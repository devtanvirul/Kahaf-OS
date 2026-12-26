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
 * multicast, ARP, VLAN-tagged frames of another interface and frames switched between customers without routing.
 * The kernel routes a frame with VLAN ID 0 like one without a tag, so it counts.
 * Included although not delivered: uploads that the firewall drops later and
 * downloads dropped by a queue on the customer interface. Merged TCP segments
 * (GRO/GSO) carry one header, so their repeated headers are not counted. */
#include "meter.h"
#include "peek.h"
#include <net/if.h>
#include <string.h>

#define OWN "netdev kahaf_usage"
enum { ETHERNET=14 };

bool meter_valid(const MeterRequest *r,size_t bytes)
{
    size_t head=offsetof(MeterRequest,rows);
    if (bytes<head || r->count>METER_MAX || bytes!=head+r->count*sizeof *r->rows ||
        r->op<METER_RESET || r->op>METER_PEEK || (r->op>=METER_READ && r->count)) return false;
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
    if (*verb=='a') for (int i=0;i<2;i++) nft_text(t,"add counter " OWN " %c%llu\n",*maps[i],key);
    for (int i=0;i<2;i++) {
        nft_text(t,"%s element " OWN " %s { %02x:%02x:%02x:%02x:%02x:%02x",verb,maps[i],
            m[0],m[1],m[2],m[3],m[4],m[5]);
        if (*verb=='a') nft_text(t," : \"%c%llu\"",*maps[i],key);
        nft_text(t," }\n");
    }
    if (*verb=='d') for (int i=0;i<2;i++) nft_text(t,"delete counter " OWN " %c%llu\n",*maps[i],key);
}

size_t meter_create(const MeterTable *next,char *out,size_t size)
{
    Text t={out,size,0,false};
    nft_text(&t,"add table " OWN "\ndelete table " OWN "\ntable " OWN " {\n"
        "set self4 { type ipv4_addr; }\nset self6 { type ipv6_addr; }\n"
        "map up { type ether_addr : counter; }\nmap down { type ether_addr : counter; }\n"
        "chain upload {\n type filter hook ingress device \"%s\" priority 0; policy accept;\n"
        " meta pkttype != host accept\n vlan id != 0 accept\n ether type 8021ad vlan id != 0 accept\n"
        " ip daddr @self4 accept\n ip6 daddr @self6 accept\n ip6 daddr fe80::/10 accept\n"
        " meta protocol { ip, ip6 } counter name ether saddr map @up\n}\n"
        "chain download {\n type filter hook egress device \"%s\" priority 0; policy accept;\n"
        " ether type { 8021q, 8021ad } accept\n"
        " ip saddr @self4 accept\n ip6 saddr @self6 accept\n ip6 saddr fe80::/10 accept\n"
        " meta protocol { ip, ip6 } counter name ether daddr map @down\n}\n}\n",
        next->device,next->device);
    nft_text_addresses(&t,OWN,&next->self);
    for (size_t i=0;i<next->count;i++) counters(&t,"add",&next->rows[i]);
    return nft_text_size(&t);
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
        nft_text(&t,"flush set " OWN " self4\nflush set " OWN " self6\n");
        nft_text_addresses(&t,OWN,&next->self);
    }
    for (size_t i=0;i<old->count;i++)
        if (!holds(next,&old->rows[i])) counters(&t,"delete",&old->rows[i]);
    for (size_t i=0;i<next->count;i++)
        if (!holds(old,&next->rows[i])) counters(&t,"add",&next->rows[i]);
    return nft_text_size(&t);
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
        sum+=nft_digest(line);
    }
    *signature=sum;
    return found==2*table->count && slot<0;
}

bool meter_remove(void) { return nft_remove(OWN); }

static char listing[NFT_TEXT];
static MeterTable next;

static enum MeterResult check(MeterTable *t,Reading *rows)
{
    uint64_t signature;
    if (!t->valid || if_nametoindex(t->device)!=t->index || !nft_list(OWN,listing) ||
        !meter_parse(listing,t,rows,&signature) || signature!=t->signature) return METER_LOST;
    return METER_OK;
}

static enum MeterResult path(void)
{
    bool offload;
    if (!nft_path(&offload)) return METER_FAILED;
    return offload ? METER_OFFLOAD : METER_OK;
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
    if (!nft_addresses(&next.self)) return METER_FAILED;
    size_t length;
    if (!t->valid) {
        if (!nft_interface(next.device)) return METER_FAILED;
        next.index=if_nametoindex(next.device);
        length=meter_create(&next,listing,sizeof listing);
    } else {
        length=meter_change(t,&next,listing,sizeof listing);
        if (!length) return METER_OK;
    }
    t->valid=false;
    if (!nft_apply(listing,length)) return METER_FAILED;
    next.valid=false;
    if (if_nametoindex(next.device)!=next.index || !nft_list(OWN,listing) ||
        !meter_parse(listing,&next,rows,&next.signature)) return METER_FAILED;
    next.valid=true;
    *t=next;
    return METER_OK;
}

void meter_request(MeterTable *t,const MeterRequest *r,MeterReply *reply)
{
    if (r->op==METER_PEEK) {
        /* Only for live speeds. It neither checks nor changes the table. */
        reply->result=meter_peek(t,reply->rows) ? METER_OK : METER_FAILED;
        reply->count=reply->result ? 0 : (uint32_t)t->count;
        return;
    }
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
    if (nft_addresses(&self) && memcmp(&self,&t->self,sizeof self)) (void)install(t,NULL,scratch);
}
