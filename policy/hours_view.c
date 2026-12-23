#define _GNU_SOURCE
#include "hours_view.h"
#include "hours.h"
#include "report.h"
#include <openssl/crypto.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static void put(unsigned char *p,int bytes,uint64_t v)
{
    for (int i=bytes;i--;v>>=8) p[i]=(unsigned char)v;
}

size_t hours_request(Admin *admin,sqlite3 *usage,const unsigned char *in,size_t n,
                     unsigned char *out,int64_t now,int64_t utc)
{
    out[0]=4;
    if (n!=75) return 1;
    Ticket t;
    memcpy(&t,in+2,sizeof t);
    bool allowed=admin_authorized(admin,&t,now);
    OPENSSL_cleanse(&t,sizeof t);
    if (!allowed) { out[0]=2; return 1; }
    int first,last;
    uint64_t customer=0;
    for (int i=0;i<8;i++) customer=customer<<8|in[66+i];
    if (customer>INT64_MAX || in[74]>=HOURS_DAYS) return 1;
    struct stat st;
    /* The collector has not written yet, or something else has this name. */
    if (!usage || lstat(HOURS_NAME,&st) || !S_ISREG(st.st_mode) || st.st_uid!=geteuid() || (st.st_mode&0077)) {
        out[0]=1;
        return 1;
    }
    if (usage_range(usage,utc,REPORT_DAY,-in[74],&first,&last)) return 1;
    memset(out,0,HOURS_REPLY);
    put(out+1,4,(uint64_t)first);
    sqlite3 *db=NULL;
    sqlite3_stmt *q=NULL;
    unsigned counted=0;
    bool ok=!sqlite3_open_v2(HOURS_NAME,&db,SQLITE_OPEN_READONLY|SQLITE_OPEN_NOFOLLOW,NULL) &&
        !sqlite3_busy_timeout(db,1000) && !sqlite3_exec(db,"PRAGMA trusted_schema=OFF",NULL,NULL,NULL) && hours_known(db) &&
        !sqlite3_prepare_v2(db,"SELECT slot,max(customer=0),coalesce(sum(up) FILTER (WHERE ?2 IN (0,customer)),0),"
            "coalesce(sum(down) FILTER (WHERE ?2 IN (0,customer)),0) FROM hour WHERE day=?1 GROUP BY slot",-1,&q,NULL) &&
        !sqlite3_bind_int(q,1,first) && !sqlite3_bind_int64(q,2,(sqlite3_int64)customer);
    int step=ok ? SQLITE_ROW : SQLITE_ERROR;
    while (step==SQLITE_ROW && (step=sqlite3_step(q))==SQLITE_ROW) {
        int slot=sqlite3_column_int(q,0);
        sqlite3_int64 up=sqlite3_column_int64(q,2),down=sqlite3_column_int64(q,3);
        if (slot<0 || slot>=HOURS_SLOTS || up<0 || down<0) { step=SQLITE_CORRUPT; break; }
        if (sqlite3_column_int(q,1)) counted|=1U<<slot;
        put(out+7+16*slot,8,(uint64_t)up);
        put(out+15+16*slot,8,(uint64_t)down);
    }
    sqlite3_finalize(q);
    sqlite3_close(db);
    if (step!=SQLITE_DONE) { out[0]=4; return 1; }
    put(out+5,2,counted);
    return HOURS_REPLY;
}
