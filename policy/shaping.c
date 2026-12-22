#include "shaping.h"
#include <string.h>

enum { MAX_LEASES=128 };
typedef struct {
    sqlite3_int64 id;
    Rates rates;
} Group;

/* Emit a fresh HTB tree for each direction. Class numbers are compact
 * local handles and never truncated customer IDs. Unmatched traffic
 * takes HTB's direct path. Never target an installed interface. */
static int direction(FILE *out,bool upload,const ShapingLease *leases,size_t count,
                     const Group *groups,size_t used,const size_t *index,unsigned pool,const bool *allow6)
{
    const char *link=upload ? "labwan" : "labcust";
    const char *match=upload ? "src_ip" : "dst_ip";
    const int priority[]={3,0,6};
    unsigned active=0;
    for (size_t i=0;i<used;i++)
        if (upload ? groups[i].rates.up : groups[i].rates.down) active++;
    if (!active) return OK;
    if (fprintf(out,"qdisc add dev %s root handle 1: htb default 0\n",link)<0) return DB_ERROR;
    if (pool && fprintf(out,"class add dev %s parent 1: classid 1:ff00 htb rate %umbit "
                        "ceil %umbit quantum 1514\n",link,pool,pool)<0) return DB_ERROR;
    for (size_t i=0;i<used;i++) {
        const Rates *r=&groups[i].rates;
        int rate=upload ? r->up : r->down;
        if (!rate) continue;
        if (pool) {
            /* Reserve half the pool equally. Higher priority can borrow
             * spare capacity first, without exceeding the owner's cap. */
            unsigned floor=pool*500/active;
            if (floor>(unsigned)rate*1000) floor=(unsigned)rate*1000;
            if (fprintf(out,"class add dev %s parent 1:ff00 classid 1:%zx htb rate %ukbit "
                        "ceil %dmbit prio %d quantum 1514\n",link,i+1,floor,rate,priority[r->priority])<0)
                return DB_ERROR;
        } else if (fprintf(out,"class add dev %s parent 1: classid 1:%zx htb rate %dmbit "
                    "ceil %dmbit prio %d quantum 1514\n",link,i+1,rate,rate,priority[r->priority])<0)
            return DB_ERROR;
        /* A single FIFO can starve the second station under saturation.
         * Bound packet count, memory and flow state per customer. */
        unsigned packets=rate>8 ? 64u : (unsigned)rate*8u;
        if (fprintf(out,"qdisc add dev %s parent 1:%zx fq_codel limit %u flows 256 "
                    "quantum 1514 memory_limit 128kb\n",link,i+1,packets)<0)
            return DB_ERROR;
    }
    for (size_t i=0;i<count;i++) {
        const Rates *r=&groups[index[i]].rates;
        if (!(upload ? r->up : r->down)) continue;
        unsigned h=leases[i].host;
        if (fprintf(out,"filter add dev %s parent 1: protocol ip pref 10 flower "
                        "%s 192.0.2.%u/32 classid 1:%zx\n",link,match,h,index[i]+1)<0 ||
            (allow6[i] && fprintf(out,"filter add dev %s parent 1: protocol ipv6 pref 11 flower "
                        "%s 2001:db8:1::%x/128 classid 1:%zx\n",link,match,h,index[i]+1)<0))
            return DB_ERROR;
    }
    return OK;
}

/* This isolated topology uses known IPv4 and IPv6 addresses. Require
 * independent active ownership of both, even when rates are unlimited. */
static bool confirmed(const ShapingLease *l,const ShapingEvidence *e,bool *v4)
{
    if (!e || !e->v4 || !e->now || e->v4->count>LEASE_LIMIT) return false;
    const char *hex="0123456789ABCDEF";
    uint8_t mac[6]={0};
    for (int i=0;i<12;i++) {
        const char *p=strchr(hex,l->mac[i]);
        if (!p || !*p) return false;
        mac[i/2]=(uint8_t)((mac[i/2]<<4)|(p-hex));
    }
    const Lease *binding=lease_lookup(e->v4,mac,e->now);
    if (!binding || binding->address!=0xc0000200u+l->host) return false;
    if (v4) *v4=true;
    const uint8_t prefix[8]={0x20,1,0xd,0xb8,0,1,0,0};
    uint8_t addr[16]={0};
    memcpy(addr,prefix,8);
    addr[15]=(uint8_t)l->host;
    return owned6(e->v6,e->count,prefix,e->interface,addr,mac,e->now);
}

/* Attach the class before source NAT while the local address and
 * Ethernet source still identify the approved station. The namespace
 * owns this table exclusively. Do not reuse fwmarks or conntrack marks. */
static int classify(FILE *out,const ShapingLease *leases,size_t count,
                    const Group *groups,const size_t *index,const bool *allow6)
{
    if (fputs("table inet labshape {\n chain classify {\n"
              " type filter hook forward priority -5; policy accept;\n"
              " iifname \"labcust\" oifname \"labwan\" meta priority set 0\n",out)<0)
        return DB_ERROR;
    for (size_t i=0;i<count;i++) {
        const char *m=leases[i].mac;
        unsigned h=leases[i].host;
        for (int family=0;family<(allow6[i] ? 2 : 1);family++) {
            if (fprintf(out," iifname \"labcust\" oifname \"labwan\" ether saddr "
                        "%.2s:%.2s:%.2s:%.2s:%.2s:%.2s ",m,m+2,m+4,m+6,m+8,m+10)<0 ||
                fprintf(out,family ? "ip6 saddr 2001:db8:1::%x " : "ip saddr 192.0.2.%u ",h)<0)
                return DB_ERROR;
            if (groups[index[i]].rates.up &&
                fprintf(out,"meta priority set 0x%08x ",0x10001u+(unsigned)index[i])<0)
                return DB_ERROR;
            if (fputs("counter accept\n",out)<0) return DB_ERROR;
        }
    }
    for (size_t i=0;i<count;i++) {
        unsigned h=leases[i].host;
        if (fprintf(out," iifname \"labwan\" oifname \"labcust\" ip daddr 192.0.2.%u counter accept\n",h)<0 ||
            (allow6[i] && fprintf(out," iifname \"labwan\" oifname \"labcust\" ip6 daddr 2001:db8:1::%x counter accept\n",
                    h)<0)) return DB_ERROR;
    }
    if (fputs(" iifname \"labwan\" oifname \"labcust\" counter drop\n"
              " iifname \"labcust\" oifname \"labwan\" counter drop\n }\n"
              " chain translate {\n type nat hook postrouting priority srcnat; policy accept;\n"
              " iifname \"labcust\" oifname \"labwan\" ip saddr 192.0.2.0/24 masquerade\n"
              " }\n}\n",out)<0 || fflush(out)) return DB_ERROR;
    return OK;
}

static int build(bool independent,sqlite3 *db,const ShapingLease *leases,size_t count,
                  const ShapingEvidence *evidence,FILE *out,FILE *classifier)
{
    if (!db || !out || !evidence || evidence->pool_up>9999 || evidence->pool_down>9999 ||
        count>MAX_LEASES || (count && !leases)) return BAD_INPUT;
    bool allow6[MAX_LEASES]={0};
    Group groups[MAX_LEASES];
    size_t index[MAX_LEASES],used=0;
    if (sqlite3_exec(db,"BEGIN",NULL,NULL,NULL)) return DB_ERROR;
    int rc=OK;
    for (size_t i=0;i<count;i++) {
        const ShapingLease *l=&leases[i];
        if (l->host<2 || l->host>254 || l->device<=0 || l->owner<=0 || l->mac[12]) {
            rc=BAD_INPUT;
            break;
        }
        for (size_t j=0;j<i;j++)
            if (leases[j].host==l->host || leases[j].device==l->device) rc=EXISTS;
        if (rc) break;
        Binding b;
        rc=registry_next_device(db,l->owner,l->device-1,&b);
        if (rc) break;
        bool v4=false;
        allow6[i]=confirmed(l,evidence,&v4);
        if (b.id!=l->device || strcmp(b.mac,l->mac) || (!allow6[i] && !(independent && v4))) { rc=STALE; break; }
        size_t slot=0;
        while (slot<used && groups[slot].id!=l->owner) slot++;
        if (slot==used) {
            Profile p;
            rc=registry_profile(db,l->owner,&p);
            if (!rc) rc=rates_latest(db,l->owner,&groups[slot].rates);
            if (rc) break;
            groups[slot].id=l->owner;
            used++;
        }
        index[i]=slot;
    }
    if (sqlite3_exec(db,"ROLLBACK",NULL,NULL,NULL)) return DB_ERROR;
    if (!rc) rc=direction(out,false,leases,count,groups,used,index,evidence->pool_down,allow6);
    if (!rc) rc=direction(out,true,leases,count,groups,used,index,evidence->pool_up,allow6);
    if (!rc && classifier) rc=classify(classifier,leases,count,groups,index,allow6);
    if (!rc && fflush(out)) rc=DB_ERROR;
    return rc;
}

int shaping_batch(sqlite3 *db,const ShapingLease *leases,size_t count,
                  const ShapingEvidence *evidence,FILE *out,FILE *classifier)
{
    return build(false,db,leases,count,evidence,out,classifier);
}

/* Rebuild the entire lab generation on a lease event. Missing or ambiguous
 * ownership revokes that station in both families, including the last one. */
static int refresh(bool independent,sqlite3 *db,const ShapingLease *candidates,size_t count,
                    const ShapingEvidence *evidence,FILE *out,FILE *classifier)
{
    if (!db || !out || !classifier || !evidence || !evidence->v4 || !evidence->now ||
        count>MAX_LEASES || (count && !candidates)) return BAD_INPUT;
    ShapingLease active[MAX_LEASES];
    size_t used=0;
    for (size_t i=0;i<count;i++) {
        const ShapingLease *item=&candidates[i];
        if (item->host<2 || item->host>254 || item->device<=0 || item->owner<=0 ||
            item->mac[12]) return BAD_INPUT;
        bool v4=false;
        if (confirmed(item,evidence,&v4) || (independent && v4)) active[used++]=*item;
    }
    return build(independent,db,active,used,evidence,out,classifier);
}

int shaping_refresh(sqlite3 *db,const ShapingLease *leases,size_t count,
                    const ShapingEvidence *e,FILE *out,FILE *rules)
{
    return refresh(false,db,leases,count,e,out,rules);
}

/* Explicit opt-in. IPv4 remains mandatory. Never infer IPv6 from IPv4. */
int shaping_refresh6(sqlite3 *db,const ShapingLease *leases,size_t count,
                     const ShapingEvidence *e,FILE *out,FILE *rules)
{
    return refresh(true,db,leases,count,e,out,rules);
}

/* Temporary ingress policy for one duplicate address pair in the lab.
 * Enforce ownership before the local ARP and NDP handlers learn a peer.
 * The NA target is independent of the IPv6 source (often link-local). */
int shaping_neighbor_rules(sqlite3 *db,const ShapingLease *l,const ShapingEvidence *e,FILE *out)
{
    if (!db || !l || !out || l->device<=0 || l->owner<=0 || l->mac[12] ||
        l->host<2 || l->host>254) return BAD_INPUT;
    Binding b;
    int rc=registry_next_device(db,l->owner,l->device-1,&b);
    if (rc) return rc;
    if (b.id!=l->device || strcmp(b.mac,l->mac) || !confirmed(l,e,NULL)) return STALE;
    const char *m=l->mac;
    char mac[18];
    if (snprintf(mac,sizeof mac,"%.2s:%.2s:%.2s:%.2s:%.2s:%.2s",
        m,m+2,m+4,m+6,m+8,m+10)!=17) return BAD_INPUT;
    unsigned h=l->host;
    int n=fprintf(out,
        "table arp lab_owner {\n chain learn {\n type filter hook input priority -20; policy accept;\n"
        " iifname \"labcust\" arp saddr ip 192.0.2.%u ether saddr != %s counter drop\n"
        " iifname \"labcust\" arp saddr ip 192.0.2.%u arp saddr ether != %s counter drop\n }\n}\n"
        "table ip6 lab_owner {\n chain learn {\n type filter hook input priority -20; policy accept;\n"
        " iifname \"labcust\" icmpv6 type nd-neighbor-advert @th,64,128 0x20010db80001000000000000000000%02x ether saddr != %s counter drop\n"
        " iifname \"labcust\" ip6 saddr 2001:db8:1::%x ether saddr != %s counter drop\n }\n}\n",
        h,mac,h,mac,h,mac,h,mac);
    return n<0 || fflush(out) ? DB_ERROR : OK;
}

int shaping_receive6(ShapingFeed6 *feed,ShapingEvidence *e,uint64_t revision,
                     uint64_t observed,const Binding6 *rows,size_t count)
{
    if (!feed || !e || !e->v4 || !e->interface || !e->now || !observed ||
        !revision || observed>e->now) return BAD_INPUT;
    if (revision<=feed->revision || observed<feed->observed ||
        observed<e->v4->clock || observed<e->now) return STALE;
    feed->revision=revision;
    feed->observed=observed;
    e->v6=feed->rows;
    e->count=0;
    if (count>256 || (count && !rows)) return BAD_INPUT;
    if (count) memmove(feed->rows,rows,count*sizeof *rows);
    /* Latch ambiguity until a fresh complete snapshot. A shorter-lived
     * competing claim disappearing must never revive an older grant. */
    for (size_t i=0;i<count;i++) {
        Binding6 *a=feed->rows+i;
        if (a->interface!=e->interface || a->expires<=e->now) continue;
        for (size_t j=0;j<i;j++) {
            Binding6 *b=feed->rows+j;
            if (b->interface!=a->interface || b->expires<=e->now ||
                memcmp(a->address,b->address,16)) continue;
            if (memcmp(a->station,b->station,6) || !a->confirmed || !b->confirmed ||
                (a->origin!=DHCP6_RESOLVED && a->origin!=SLAAC_CONFIRMED) ||
                (b->origin!=DHCP6_RESOLVED && b->origin!=SLAAC_CONFIRMED))
                a->confirmed=b->confirmed=false;
        }
    }
    e->count=count;
    return OK;
}
