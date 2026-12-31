#define _POSIX_C_SOURCE 200809L
#include <time.h>
#include "report_service.h"
#include <openssl/crypto.h>
#include <openssl/rand.h>
#include <string.h>

enum { LOGIN=1, LOGOUT=2, DIRECTORY=3, BINDINGS=4, DEVICES=5, CHART=6, BILLING=7, QUOTE=8 };
enum { SUCCESS, ABSENT, DENIED, WAIT, INVALID_FRAME, UNAVAILABLE };
enum { BASE=66+REPORT_SCOPE, ROWS=3, WIDTH=45, BUCKET=37 };
_Static_assert(sizeof(Ticket)==64 && (int)REPORT_PACKET<=(int)OUTPUT,"private protocol bounds");
_Static_assert(3+REPORT_TOKEN+BUCKET+ROWS*WIDTH==REPORT_PACKET,"report layout");

static sqlite3_int64 id(const unsigned char *p)
{
    if (*p&128) return -1;
    sqlite3_int64 v=0;
    for (int i=0;i<8;i++) v=v*256+p[i];
    return v;
}

static void put(unsigned char *p,int size,uint64_t value)
{
    while (size) {
        p[--size]=(unsigned char)value;
        value>>=8;
    }
}

int report_day(int64_t utc)
{
    if (utc<0 || utc>253402300799LL-21600) return 0;
    time_t t=(time_t)(utc+21600);
    struct tm local;
    if ((int64_t)t!=utc+21600 || !gmtime_r(&t,&local)) return 0;
    return (local.tm_year+1900)*10000+(local.tm_mon+1)*100+local.tm_mday;
}

void report_entry(unsigned char *out,const Entry *e)
{
    const Account *a=&e->account;
    /* 5 only in replies: the details of this receipt were deleted. */
    bool deleted=e->op==POLICY && e->basis==PAID_END;
    uint64_t fields[]={a->id,a->revision,deleted ? 5 : e->op,a->last_day,e->amount,e->months,
                       a->plan.fee,a->plan.credit,a->plan.end,e->base_revision};
    for (size_t i=0;i<10;i++) put(out+8*i,8,fields[i]);
}

static void bucket(unsigned char *p,const UsageBucket *b)
{
    put(p,4,b->first);
    put(p+4,4,b->last);
    put(p+8,2,b->elapsed);
    put(p+10,2,b->recorded);
    p[12]=(unsigned char)b->flags;
    put(p+13,8,b->up);
    put(p+21,8,b->down);
    put(p+29,8,b->total);
}

static int version(sqlite3 *db,int64_t *v)
{
    sqlite3_stmt *q=NULL;
    int rc=sqlite3_prepare_v2(db,"PRAGMA main.data_version",-1,&q,NULL);
    if (!rc) {
        rc=sqlite3_step(q);
        if (rc==SQLITE_ROW) {
            *v=sqlite3_column_int64(q,0);
            rc=SQLITE_OK;
        }
    }
    sqlite3_finalize(q);
    return rc;
}

/* Historical devices remain reportable only under the original owner. */
static int owned(sqlite3 *db,sqlite3_int64 owner,sqlite3_int64 device)
{
    sqlite3_stmt *q=NULL;
    int rc=sqlite3_prepare_v2(db,"SELECT 1 FROM usage_cursor WHERE customer=? AND device=?",
                              -1,&q,NULL);
    if (!rc) rc=sqlite3_bind_int64(q,1,owner);
    if (!rc) rc=sqlite3_bind_int64(q,2,device);
    if (!rc) rc=sqlite3_step(q);
    sqlite3_finalize(q);
    return rc==SQLITE_ROW ? SUCCESS : rc==SQLITE_DONE ? ABSENT : UNAVAILABLE;
}

static int read_report(ReportService *s,const Ticket *ticket,const unsigned char *in,
                       size_t n,unsigned char *out,int64_t now,int64_t utc)
{
    sqlite3_int64 owner=id(in+66),device=id(in+74);
    int mode=in[82],offset=-(in[83]*256+in[84]);
    /* Owner zero asks for a chart of all customers together. */
    if (owner<0 || device<0 || mode>REPORT_YEAR || offset< -30000 ||
        (in[1]==DEVICES ? device || !owner : device && !owner)) return INVALID_FRAME;

    /* Reuse the existing authenticated read on every page. Require an exact
     * active registry ID rather than silently advancing to the next customer. */
    CustomerView view;
    int rc=!owner ? admin_authorized(&s->admin,ticket,now) ? OK : FORBIDDEN :
        admin_next_customer(&s->admin,ticket,now,s->billing,owner-1,&view);
    if (rc==FORBIDDEN) return DENIED;
    if (rc==MISSING || (!rc && owner && view.profile.id!=owner)) return ABSENT;
    if (rc || !s->ledger || sqlite3_db_readonly(s->ledger,"main")!=1) return UNAVAILABLE;

    ReportWalk *w=&s->walk;
    bool first=n==BASE;
    if (first) {
        OPENSSL_cleanse(w,sizeof *w);
        memcpy(w->scope,in+66,REPORT_SCOPE);
        w->deadline=now+60;
        w->utc=utc;
        if (version(s->ledger,&w->version)) return UNAVAILABLE;
    } else {
        if (w->operation!=in[1] || now>=w->deadline ||
            memcmp(w->scope,in+66,REPORT_SCOPE) ||
            CRYPTO_memcmp(w->token,in+BASE,REPORT_TOKEN)) return INVALID_FRAME;
    }
    /* Consume the handle before any database or encoding failure. */
    w->operation=0;
    unsigned char *summary=out+3+REPORT_TOKEN,*rows=summary+BUCKET;
    bool more;
    if (in[1]==DEVICES) {
        UsagePage page;
        rc=usage_devices(s->ledger,owner,w->utc,mode,offset,ROWS,&w->data.pages,&page);
        if (rc) return rc==SQLITE_RANGE ? INVALID_FRAME : UNAVAILABLE;
        bucket(summary,&page.account);
        out[1]=(unsigned char)page.count;
        for (int i=0;i<page.count;i++) {
            put(rows,8,page.rows[i].device);
            bucket(rows+8,&page.rows[i].period);
            rows+=WIDTH;
        }
        more=page.more;
    } else {
        UsageReport *chart=&w->data.chart;
        if (first) {
            if (device && (rc=owned(s->ledger,owner,device))!=SUCCESS) return rc;
            rc=usage_report(s->ledger,owner ? owner : REPORT_EVERYONE,device,w->utc,mode,offset,chart);
            if (rc) return rc==SQLITE_RANGE ? INVALID_FRAME : UNAVAILABLE;
        }
        bucket(summary,&chart->period);
        while (out[1]<ROWS && w->index<chart->count) {
            put(rows,8,w->index+1);
            bucket(rows+8,&chart->buckets[w->index++]);
            rows+=WIDTH;
            out[1]++;
        }
        more=w->index<chart->count;
    }
    int64_t current=0;
    if (version(s->ledger,&current) || current!=w->version) return UNAVAILABLE;
    if (more) {
        if (RAND_bytes(w->token,REPORT_TOKEN)!=1) return UNAVAILABLE;
        memcpy(out+3,w->token,REPORT_TOKEN);
        out[2]=1;
        w->operation=in[1];
    } else OPENSSL_cleanse(w,sizeof *w);
    return SUCCESS;
}

size_t report_request(ReportService *s,unsigned char *in,size_t n,unsigned char *out,
                      int64_t monotonic,int64_t utc)
{
    memset(out,0,OUTPUT);
    out[0]=INVALID_FRAME;
    if (n<2 || n>INPUT || in[0]!=1) return 1;
    Ticket ticket={0};
    int rc=BAD_INPUT;
    size_t len=1;
    if (in[1]==LOGIN) {
        if (memchr(in+2,0,n-2)) return 1;
        in[n]=0;
        rc=admin_login(&s->admin,&s->verifier,(char *)in+2,monotonic,&ticket);
        if (!rc) {
            memcpy(out+1,&ticket,sizeof ticket);
            len+=sizeof ticket;
        }
    } else if (n>=66) {
        memcpy(&ticket,in+2,sizeof ticket);
        if (in[1]==LOGOUT && n==66) rc=admin_logout(&s->admin,&ticket,monotonic);
        else if (in[1]==DIRECTORY && n==74 && id(in+66)>=0) {
            CustomerView row;
            rc=admin_next_customer(&s->admin,&ticket,monotonic,s->billing,id(in+66),&row);
            if (!rc) {
                int day=report_day(utc);
                if (!day) rc=DB_ERROR;
                else {
                    Plan p=row.account.plan;
                    int64_t fields[]={row.profile.id,row.profile.count,row.profile.cap,
                                      p.fee,p.end,billing_state(&p,day)};
                    for (int i=0;i<6;i++) put(out+1+8*i,8,fields[i]);
                    memcpy(out+49,row.profile.name,129);
                    memcpy(out+178,row.profile.phone,33);
                    len=211;
                }
            }
        } else if (in[1]==QUOTE && n==84 && in[82]<=1 && in[83]<=DAILY && id(in+74)>0) {
            Entry e;
            rc=admin_billing_entry(&s->admin,&ticket,monotonic,s->billing,id(in+66),0,&e);
            if (!rc) {
                int day=report_day(utc),months=0;
                Plan next;
                int64_t amount=id(in+74);
                if (!day || day<e.account.last_day) rc=DB_ERROR;
                else if (e.account.monthly_only && in[83]==AUTO) {
                    /* Quotes and commits both use the paid-through anchor. */
                    if (in[82]) rc=amount>120 ? BAD_INPUT : (int)billing_amount(&e.account.plan,(int)amount,&amount);
                    if (!rc) rc=billing_daily(&e.account,day,amount,&next,&months);
                }
                else if (in[82]) rc=amount>120 ? BAD_INPUT : in[83]==DAILY ?
                    (int)billing_total(&e.account,day,(int)amount,&amount) :
                    (int)billing_amount(&e.account.plan,(int)amount,&amount);
                if (!rc) rc=in[83]==DAILY ? billing_daily(&e.account,day,amount,&next,&months) :
                    billing_quote(&e.account.plan,day,amount,(enum Basis)in[83],&next,&months);
                if (rc==RANGE_ERROR) rc=BAD_INPUT;
                if (!rc) {
                    uint64_t fields[]={e.account.id,e.account.revision,day,amount,months,
                                       next.fee,next.credit,next.end};
                    for (size_t i=0;i<8;i++) put(out+1+8*i,8,fields[i]);
                    len=65;
                }
            }
        } else if (in[1]==BILLING && n==82) {
            Entry e;
            rc=admin_billing_entry(&s->admin,&ticket,monotonic,s->billing,id(in+66),id(in+74),&e);
            if (!rc) {
                report_entry(out+1,&e);
                len=81;
            }
        } else if (in[1]==BINDINGS && n==82 && id(in+66)>0 && id(in+74)>=0) {
            Binding b;
            rc=admin_next_device(&s->admin,&ticket,monotonic,s->billing,id(in+66),id(in+74),&b);
            if (!rc) {
                put(out+1,8,b.id);
                memcpy(out+9,b.mac,12);
                len=21;
            }
        } else if ((in[1]==DEVICES || in[1]==CHART) && (n==BASE || n==BASE+REPORT_TOKEN)) {
            int status=read_report(s,&ticket,in,n,out,monotonic,utc);
            OPENSSL_cleanse(&ticket,sizeof ticket);
            if (status) OPENSSL_cleanse(out,OUTPUT);
            out[0]=(unsigned char)status;
            return status ? 1 : REPORT_PACKET;
        }
    }
    OPENSSL_cleanse(&ticket,sizeof ticket);
    if (!rc && (in[1]==LOGIN || in[1]==LOGOUT)) OPENSSL_cleanse(&s->walk,sizeof s->walk);
    out[0]=rc==OK ? SUCCESS : rc==MISSING ? ABSENT : rc==FORBIDDEN ? DENIED : rc==THROTTLED ? WAIT :
           rc==BAD_INPUT ? INVALID_FRAME : UNAVAILABLE;
    return len;
}
