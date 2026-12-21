#include "leases.h"
#include <arpa/inet.h>
#include <string.h>

static bool parse(char *line, uint32_t gateway, Lease *out)
{
    char *part[5];
    for (int i=0;i<5;i++) {
        part[i]=line;
        size_t n=strcspn(line," ");
        if (!n || (i==4 ? line[n]!=0 : line[n]!=' ')) return false;
        if (i<4) { line[n]=0; line+=n+1; }
    }
    uint64_t expiry=0;
    for (char *p=part[0];*p;p++) {
        if (*p<'0' || *p>'9') return false;
        unsigned d=(unsigned)(*p-'0');
        if (expiry>(UINT64_MAX-d)/10) return false;
        expiry=expiry*10+d;
    }
    struct in_addr addr;
    if (!expiry || inet_pton(AF_INET,part[2],&addr)!=1) return false;
    uint32_t ip=ntohl(addr.s_addr);
    if ((ip>>8)!=(gateway>>8) || ip==gateway || !(ip&255) || (ip&255)==255)
        return false;
    *out=(Lease){.address=ip,.expires=expiry};
    if (strlen(part[1])!=17) return false;
    for (int i=0;i<6;i++) {
        if (i && part[1][3*i-1]!=':') return false;
        for (int j=0;j<2;j++) {
            char c=part[1][3*i+j];
            if (c>='A' && c<='F') c=(char)(c-'A'+'a');
            const char *digits="0123456789abcdef";
            const char *p=strchr(digits,c);
            if (!p) return false;
            out->mac[i]=(uint8_t)(out->mac[i]*16+(p-digits));
        }
    }
    return !(out->mac[0]&1) && memcmp(out->mac,(uint8_t[6]){0},6)!=0;
}

enum LeaseResult lease_update(LeaseTable *table, FILE *source, uint32_t gateway,
                              uint64_t revision, uint64_t now)
{
    if (!table) return LEASE_INVALID;
    if (revision<=table->revision) return LEASE_STALE;
    table->revision=revision;
    table->count=0;
    if (!now || now<table->clock) return LEASE_INVALID;
    table->clock=now;
    if (!source) return LEASE_INVALID;
    char line[1024];
    size_t used=0, rows=0, count=0;
    int c;
    while ((c=fgetc(source))!=EOF) {
        if (c!='\n') {
            if (c<32 || c>126 || used>=sizeof line-1) return LEASE_INVALID;
            line[used++]=(char)c;
            continue;
        }
        line[used]=0;
        used=0;
        Lease item;
        if (++rows>LEASE_LIMIT || !parse(line,gateway,&item)) return LEASE_INVALID;
        if (item.expires<=now) continue;
        for (size_t i=0;i<count;i++) {
            Lease *old=&table->items[i];
            if (old->address==item.address || !memcmp(old->mac,item.mac,6))
                item.conflict=old->conflict=true;
        }
        table->items[count++]=item;
    }
    if (used || ferror(source)) return LEASE_INVALID;
    table->count=count;
    return LEASE_OK;
}

const Lease *lease_lookup(LeaseTable *table,const uint8_t mac[6],uint64_t now)
{
    if (!table || !mac) return NULL;
    if (now<table->clock) {
        table->count=0;
        return NULL;
    }
    table->clock=now;
    for (size_t i=0;i<table->count;i++) {
        const Lease *item=&table->items[i];
        if (!item->conflict && item->expires>now && !memcmp(item->mac,mac,6))
            return item;
    }
    return NULL;
}
