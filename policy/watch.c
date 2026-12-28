#include "watch.h"
#include "nearby.h"
#include "told.h"
#include <openssl/hmac.h>
#include <stdio.h>
#include <string.h>

static void put(unsigned char *p,int bytes,unsigned v)
{
    if (bytes==2 && v>65535) v=65535;
    for (int i=bytes;i--;v>>=8) p[i]=(unsigned char)v;
}

static bool customers(sqlite3 *db,unsigned char *out,int today,int yesterday)
{
    unsigned count[4]={0};
    sqlite3_stmt *q=NULL;
    /* The last receipt holds the account of today, as in the overview. */
    int step=sqlite3_prepare_v2(db,"SELECT l.until_day,l.anchor,l.grace,l.fee,l.credit,l.blocked,l.forced "
        "FROM customer c JOIN ledger l ON l.id=c.id AND l.rev=(SELECT max(last.rev) FROM ledger last WHERE last.id=c.id) "
        "WHERE c.retired=0",-1,&q,NULL) ? SQLITE_ERROR : SQLITE_ROW;
    while (step==SQLITE_ROW && (step=sqlite3_step(q))==SQLITE_ROW) {
        Plan p={sqlite3_column_int(q,0),sqlite3_column_int(q,1),sqlite3_column_int(q,2),
                sqlite3_column_int64(q,3),sqlite3_column_int64(q,4),sqlite3_column_int(q,5),sqlite3_column_int(q,6)};
        enum State is=billing_state(&p,today);
        if (is!=EXPIRED && is!=GRACE) continue;
        count[is==GRACE]++;
        if (billing_state(&p,yesterday)!=is) count[2+(is==GRACE)]++;
    }
    for (int i=0;i<4;i++) put(out+2*i,2,count[i]);
    return !sqlite3_finalize(q) && step==SQLITE_DONE;
}

static bool strangers(const char *interface,const Verifier *verifier,sqlite3 *db,unsigned char *out,int64_t wall)
{
    static NearbyRow rows[NEARBY_MAX];
    static const char use[]="Kahaf mark of a device";
    size_t count;
    sqlite3_stmt *q=NULL;
    out[0]=nearby_list(interface,wall,rows,&count);
    if (!out[0]) return true;
    bool ok=!sqlite3_prepare_v2(db,"SELECT 1 FROM device WHERE mac=?",-1,&q,NULL);
    for (size_t i=0;ok && i<count && out[1]<WATCH_MARKS;i++) {
        if (rows[i].state==NEARBY_LEASE) continue;
        const unsigned char *m=rows[i].mac;
        char hex[13];
        snprintf(hex,sizeof hex,"%02X%02X%02X%02X%02X%02X",m[0],m[1],m[2],m[3],m[4],m[5]);
        sqlite3_reset(q);
        int step=sqlite3_bind_text(q,1,hex,-1,SQLITE_STATIC) ? SQLITE_ERROR : sqlite3_step(q);
        if (step==SQLITE_ROW) continue;
        unsigned char text[sizeof use+6],mark[32];
        unsigned size=0;
        memcpy(text,use,sizeof use);
        memcpy(text+sizeof use,m,6);
        ok=step==SQLITE_DONE && HMAC(EVP_sha256(),verifier->digest,sizeof verifier->digest,text,sizeof text,mark,&size) && size==32;
        if (ok) memcpy(out+WATCH_HEAD-14+WATCH_MARK*out[1]++,mark,WATCH_MARK);
    }
    return !sqlite3_finalize(q) && ok;
}

size_t watch_reply(const char *interface,enum LinkState line,const Verifier *verifier,sqlite3 *db,
                   unsigned char *out,int64_t wall,int today,int yesterday)
{
    memset(out,0,WATCH_REPLY);
    put(out+1,4,(unsigned)today);
    out[13]=(unsigned char)line;
    int64_t newest;
    put(out+16,2,told_count(db,&newest));
    put(out+18,4,(unsigned)newest);
    if (today && yesterday && customers(db,out+5,today,yesterday) && strangers(interface,verifier,db,out+14,wall))
        return WATCH_REPLY;
    memset(out,0,WATCH_REPLY);
    out[0]=5;
    return 1;
}
