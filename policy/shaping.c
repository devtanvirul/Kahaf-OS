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
                     const Group *groups,size_t used,const size_t *index)
{
    const char *link=upload ? "labwan" : "labcust";
    const char *match=upload ? "src_ip" : "dst_ip";
    const int priority[]={3,0,6};
    bool started=false;
    for (size_t i=0;i<used;i++) {
        const Rates *r=&groups[i].rates;
        int rate=upload ? r->up : r->down;
        if (!rate) continue;
        if (!started && fprintf(out,"qdisc add dev %s root handle 1: htb default 0\n",link)<0)
            return DB_ERROR;
        started=true;
        if (fprintf(out,"class add dev %s parent 1: classid 1:%zx htb rate %dmbit "
                    "ceil %dmbit prio %d quantum 1514\n",link,i+1,rate,rate,priority[r->priority])<0)
            return DB_ERROR;
    }
    for (size_t i=0;i<count;i++) {
        const Rates *r=&groups[index[i]].rates;
        if (!(upload ? r->up : r->down)) continue;
        unsigned h=leases[i].host;
        if (fprintf(out,"filter add dev %s parent 1: protocol ip pref 10 flower "
                        "%s 192.0.2.%u/32 classid 1:%zx\n",link,match,h,index[i]+1)<0 ||
            fprintf(out,"filter add dev %s parent 1: protocol ipv6 pref 11 flower "
                        "%s 2001:db8:1::%x/128 classid 1:%zx\n",link,match,h,index[i]+1)<0)
            return DB_ERROR;
    }
    return OK;
}

int shaping_batch(sqlite3 *db,const ShapingLease *leases,size_t count,FILE *out)
{
    if (!db || !out || count>MAX_LEASES || (count && !leases)) return BAD_INPUT;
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
        if (b.id!=l->device || strcmp(b.mac,l->mac)) { rc=STALE; break; }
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
    if (!rc) rc=direction(out,false,leases,count,groups,used,index);
    if (!rc) rc=direction(out,true,leases,count,groups,used,index);
    if (!rc && fflush(out)) rc=DB_ERROR;
    return rc;
}
