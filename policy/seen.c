#define _GNU_SOURCE
#include "seen.h"
#include <openssl/crypto.h>
#include <stdio.h>
#include <string.h>

static void note(SeenList *l,const unsigned char *mac,int64_t at)
{
    size_t oldest=0,i=0;
    while (i<l->count && memcmp(l->rows[i].mac,mac,6)) {
        if (l->rows[i].at<l->rows[oldest].at) oldest=i;
        i++;
    }
    if (i==l->count) {
        if (i==SEEN_MAX) i=oldest;
        else l->count++;
        memcpy(l->rows[i].mac,mac,6);
        l->rows[i].at=at;
    } else if (at>l->rows[i].at) l->rows[i].at=at;
}

static bool look(SeenList *l,const char *interface,int64_t boot)
{
    static NearbyRow rows[NEARBY_MAX];
    size_t count;
    /* Only the kernel table. A lease says nothing about presence. */
    if (!nearby_seen(interface,rows,&count)) return false;
    for (size_t i=0;i<count;i++) if (rows[i].age>=0) note(l,rows[i].mac,boot-rows[i].age);
    l->polled=boot;
    return true;
}

void seen_poll(SeenList *l,const char *interface,int64_t boot)
{
    if (l->polled && boot<l->polled+SEEN_EVERY) return;
    /* Without the interface, try again a minute later. */
    if (!look(l,interface,boot)) l->polled=boot;
}

/* Three months back is enough here, and bounds the search. */
static int last_usage(sqlite3 *usage,sqlite3_int64 owner,sqlite3_int64 device,int today)
{
    if (!usage || !today) return 0;
    int month=today/10000*12+today/100%100-1-3,day=0;
    sqlite3_stmt *q=NULL;
    if (!sqlite3_prepare_v2(usage,"SELECT day FROM usage_daily WHERE day>=?1 AND customer=?2 AND device=?3 "
            "AND (up>0 OR down>0) ORDER BY day DESC LIMIT 1",-1,&q,NULL) &&
        !sqlite3_bind_int(q,1,month/12*10000+(month%12+1)*100+today%100) && !sqlite3_bind_int64(q,2,owner) &&
        !sqlite3_bind_int64(q,3,device) && sqlite3_step(q)==SQLITE_ROW) day=sqlite3_column_int(q,0);
    sqlite3_finalize(q);
    return day;
}

static void put(unsigned char *p,int bytes,uint64_t v)
{
    for (int i=bytes;i--;v>>=8) p[i]=(unsigned char)v;
}

size_t seen_request(SeenList *l,const char *interface,Admin *admin,sqlite3 *db,sqlite3 *usage,
                    const unsigned char *in,size_t n,unsigned char *out,int64_t now,int64_t boot,int today)
{
    out[0]=4;
    if (n!=72) return 1;
    Ticket t;
    memcpy(&t,in+2,sizeof t);
    bool allowed=admin_authorized(admin,&t,now);
    OPENSSL_cleanse(&t,sizeof t);
    if (!allowed) { out[0]=2; return 1; }
    memset(out,0,SEEN_REPLY);
    out[1]=look(l,interface,boot);
    char after[13];
    snprintf(after,sizeof after,"%02X%02X%02X%02X%02X%02X",in[66],in[67],in[68],in[69],in[70],in[71]);
    sqlite3_stmt *q=NULL;
    int step=sqlite3_prepare_v2(db,"SELECT mac,owner,id FROM device WHERE mac>? ORDER BY mac LIMIT ?",-1,&q,NULL) ||
        sqlite3_bind_text(q,1,after,-1,SQLITE_STATIC) || sqlite3_bind_int(q,2,SEEN_PAGE) ? SQLITE_ERROR : SQLITE_ROW;
    size_t used=0;
    while (step==SQLITE_ROW && (step=sqlite3_step(q))==SQLITE_ROW) {
        unsigned m[6];
        const char *mac=(const char *)sqlite3_column_text(q,0);
        if (!mac || sscanf(mac,"%2X%2X%2X%2X%2X%2X",m,m+1,m+2,m+3,m+4,m+5)!=6) { step=SQLITE_ERROR; break; }
        unsigned char *p=out+3+SEEN_ROW*used++;
        for (int i=0;i<6;i++) p[i]=(unsigned char)m[i];
        put(p+6,8,(uint64_t)sqlite3_column_int64(q,1));
        uint64_t age=UINT32_MAX;
        for (size_t i=0;i<l->count;i++) if (!memcmp(l->rows[i].mac,p,6)) {
            int64_t past=boot-l->rows[i].at;
            age=past<0 ? 0 : past<UINT32_MAX ? (uint64_t)past : UINT32_MAX;
        }
        put(p+14,4,age);
        put(p+18,4,(uint64_t)last_usage(usage,sqlite3_column_int64(q,1),sqlite3_column_int64(q,2),today));
    }
    if (sqlite3_finalize(q) || step!=SQLITE_DONE) { out[0]=4; return 1; }
    out[2]=(unsigned char)used;
    return SEEN_REPLY;
}
