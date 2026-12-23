#include "totals.h"
#include "report.h"
#include <openssl/crypto.h>
#include <string.h>

static void put(unsigned char *p,int bytes,uint64_t v)
{
    for (int i=bytes;i--;v>>=8) p[i]=(unsigned char)v;
}

size_t totals_request(Admin *admin,sqlite3 *usage,const unsigned char *in,size_t n,
                      unsigned char *out,int64_t now,int64_t utc)
{
    out[0]=4;
    if (n!=71) return 1;
    Ticket t;
    memcpy(&t,in+2,sizeof t);
    bool allowed=admin_authorized(admin,&t,now);
    OPENSSL_cleanse(&t,sizeof t);
    if (!allowed) { out[0]=2; return 1; }
    if (!usage) { out[0]=1; return 1; }
    int first,last;
    if (usage_range(usage,utc,in[66],-(in[67]*256+in[68]),&first,&last)) return 1;
    memset(out,0,TOTALS_REPLY);
    put(out+3,4,(uint64_t)first);
    put(out+7,4,(uint64_t)last);
    /* Device zero is the total of an account. */
    sqlite3_stmt *q=NULL;
    int step=sqlite3_prepare_v2(usage,"SELECT customer,sum(up) AS u,sum(down) AS d FROM usage_daily "
            "WHERE day BETWEEN ?1 AND ?2 AND device=0 GROUP BY customer "
            "ORDER BY u+d DESC,customer LIMIT ?3 OFFSET ?4",-1,&q,NULL) ||
        sqlite3_bind_int(q,1,first) || sqlite3_bind_int(q,2,last) || sqlite3_bind_int(q,3,TOTALS_PAGE+1) ||
        sqlite3_bind_int(q,4,in[69]*256+in[70]) ? SQLITE_ERROR : SQLITE_ROW;
    while (step==SQLITE_ROW && (step=sqlite3_step(q))==SQLITE_ROW) {
        if (out[1]==TOTALS_PAGE) { out[2]=1; continue; }
        unsigned char *row=out+11+TOTALS_ROW*out[1]++;
        for (int i=0;i<3;i++) {
            sqlite3_int64 v=sqlite3_column_int64(q,i);
            if (v<0) step=SQLITE_CORRUPT;
            put(row+8*i,8,(uint64_t)v);
        }
    }
    /* A locked store is not a broken one. Ask the page to try again. */
    if (sqlite3_finalize(q) || step!=SQLITE_DONE) { out[0]=4; return 1; }
    return TOTALS_REPLY;
}
