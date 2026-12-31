#include "device_totals.h"
#include "report.h"
#include <openssl/crypto.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { HEAD=15 };
_Static_assert(HEAD+DEVICE_TOTALS_PAGE*DEVICE_TOTALS_ROW<=DEVICE_TOTALS_REPLY,"a page fits");

static void put(unsigned char *p,int bytes,uint64_t v)
{
    for (int i=bytes;i--;v>>=8) p[i]=(unsigned char)v;
}

typedef struct { sqlite3_int64 device,owner,up,down; int days; unsigned char mac[6]; } Sum;

static int by_device(const void *a,const void *b)
{
    sqlite3_int64 x=((const Sum *)a)->device,y=((const Sum *)b)->device;
    return x<y ? -1 : x>y;
}

static int by_mac(const void *a,const void *b)
{
    return memcmp(((const Sum *)a)->mac,((const Sum *)b)->mac,6);
}

/* The registered devices after one MAC, one more than a page holds. */
static bool devices(sqlite3 *db,const unsigned char *after,Sum *rows,size_t *count)
{
    char text[13];
    snprintf(text,sizeof text,"%02X%02X%02X%02X%02X%02X",after[0],after[1],after[2],after[3],after[4],after[5]);
    sqlite3_stmt *q=NULL;
    int step=sqlite3_prepare_v2(db,"SELECT mac,owner,id FROM device WHERE mac>? ORDER BY mac LIMIT ?",-1,&q,NULL) ||
        sqlite3_bind_text(q,1,text,-1,SQLITE_STATIC) || sqlite3_bind_int(q,2,DEVICE_TOTALS_PAGE+1) ? SQLITE_ERROR : SQLITE_ROW;
    while (step==SQLITE_ROW && (step=sqlite3_step(q))==SQLITE_ROW) {
        unsigned m[6];
        const char *mac=(const char *)sqlite3_column_text(q,0);
        if (!mac || sscanf(mac,"%2X%2X%2X%2X%2X%2X",m,m+1,m+2,m+3,m+4,m+5)!=6) { step=SQLITE_ERROR; break; }
        Sum *row=&rows[(*count)++];
        *row=(Sum){.owner=sqlite3_column_int64(q,1),.device=sqlite3_column_int64(q,2)};
        for (int i=0;i<6;i++) row->mac[i]=(unsigned char)m[i];
    }
    return !sqlite3_finalize(q) && step==SQLITE_DONE;
}

/* One walk over the days for the whole page. The key of the records begins
 * with the day, so a question for every device would repeat that walk. */
static bool add_up(sqlite3 *usage,int first,int last,Sum *rows,size_t count)
{
    sqlite3_stmt *q=NULL;
    int step=sqlite3_prepare_v2(usage,"SELECT device,customer,up,down FROM usage_daily WHERE day BETWEEN ?1 AND ?2 AND device>0",-1,&q,NULL) ||
        sqlite3_bind_int(q,1,first) || sqlite3_bind_int(q,2,last) ? SQLITE_ERROR : SQLITE_ROW;
    while (step==SQLITE_ROW && (step=sqlite3_step(q))==SQLITE_ROW) {
        Sum key={.device=sqlite3_column_int64(q,0)};
        Sum *row=bsearch(&key,rows,count,sizeof *rows,by_device);
        if (!row || row->owner!=sqlite3_column_int64(q,1)) continue;
        sqlite3_int64 up=sqlite3_column_int64(q,2),down=sqlite3_column_int64(q,3);
        if (up<0 || down<0 || row->up>INT64_MAX-up || row->down>INT64_MAX-down) { step=SQLITE_CORRUPT; break; }
        row->up+=up;
        row->down+=down;
        row->days++;
    }
    return !sqlite3_finalize(q) && step==SQLITE_DONE;
}

static bool oldest(sqlite3 *usage,int *day)
{
    sqlite3_stmt *q=NULL;
    bool ok=!sqlite3_prepare_v2(usage,"SELECT coalesce(min(day),0) FROM usage_daily",-1,&q,NULL) && sqlite3_step(q)==SQLITE_ROW;
    if (ok) *day=sqlite3_column_int(q,0);
    return !sqlite3_finalize(q) && ok;
}

size_t device_totals_request(Admin *admin,sqlite3 *db,sqlite3 *usage,const unsigned char *in,size_t n,
                             unsigned char *out,int64_t now,int64_t utc)
{
    out[0]=4;
    if (n!=75) return 1;
    Ticket t;
    memcpy(&t,in+2,sizeof t);
    bool allowed=admin_authorized(admin,&t,now);
    OPENSSL_cleanse(&t,sizeof t);
    if (!allowed) { out[0]=2; return 1; }
    if (!usage) { out[0]=1; return 1; }
    const int period=in[66],back=in[67]*256+in[68];
    int first,last,kept=0;
    if (period>DEVICE_TOTALS_KEPT || (period==DEVICE_TOTALS_KEPT && back) ||
        usage_range(usage,utc,period==DEVICE_TOTALS_KEPT ? REPORT_DAY : period,-back,&first,&last) || !oldest(usage,&kept)) return 1;
    if (period==DEVICE_TOTALS_KEPT && kept && kept<first) first=kept;
    Sum rows[DEVICE_TOTALS_PAGE+1];
    size_t count=0;
    if (!devices(db,in+69,rows,&count)) return 1;
    const bool more=count>DEVICE_TOTALS_PAGE;
    if (more) count=DEVICE_TOTALS_PAGE;
    qsort(rows,count,sizeof *rows,by_device);
    /* A locked store is not a broken one. Ask the page to try again. */
    if (!add_up(usage,first,last,rows,count)) return 1;
    qsort(rows,count,sizeof *rows,by_mac);
    memset(out,0,DEVICE_TOTALS_REPLY);
    out[1]=(unsigned char)count;
    out[2]=more;
    put(out+3,4,(uint64_t)first);
    put(out+7,4,(uint64_t)last);
    put(out+11,4,(uint64_t)kept);
    for (size_t i=0;i<count;i++) {
        unsigned char *p=out+HEAD+DEVICE_TOTALS_ROW*i;
        memcpy(p,rows[i].mac,6);
        put(p+6,4,(uint64_t)rows[i].days);
        put(p+10,8,(uint64_t)rows[i].up);
        put(p+18,8,(uint64_t)rows[i].down);
    }
    return DEVICE_TOTALS_REPLY;
}
