#define _POSIX_C_SOURCE 200809L
#include "told.h"
#include "guard.h"
#include "payment_note.h"
#include <openssl/crypto.h>
#include <string.h>
#include <unistd.h>

/* The same number as in the worker: the disk is full or fails. */
enum { STATUS_STORAGE=7 };

static int64_t number(const unsigned char *p)
{
    if (*p&128) return -1;
    int64_t value=0;
    for (int i=0;i<8;i++) value=value*256+p[i];
    return value;
}

static unsigned char *put(unsigned char *p,int size,uint64_t value)
{
    for (int i=size;i--;value>>=8) p[i]=(unsigned char)value;
    return p+size;
}

/* A claim that still asks something: the account is as it was, and the customer exists. */
static bool waits(sqlite3 *db,const Claim *c,Entry *e,Profile *p)
{
    return !store_latest(db,(uint64_t)c->owner,e) && claim_open(c,(int64_t)e->account.revision) && !registry_profile(db,c->owner,p);
}

unsigned told_count(sqlite3 *db,int64_t *newest)
{
    unsigned count=0;
    *newest=0;
    Claim c={0};
    Entry e;
    Profile p;
    while (!claim_next(c.owner,&c)) {
        if (!waits(db,&c,&e,&p)) continue;
        count++;
        if (c.at>*newest) *newest=c.at;
    }
    return count;
}

int told_day(sqlite3_int64 owner,int64_t revision,int64_t amount,int today)
{
    Claim c;
    return !claim_read(owner,&c) && claim_open(&c,revision) && c.amount==amount && c.day<today ? c.day : 0;
}

/* The same transaction ID in another claim or in a payment that counts. */
static bool repeated(sqlite3 *db,const Claim *claim)
{
    if (!*claim->tx) return false;
    Claim c={0};
    while (!claim_next(c.owner,&c)) if (c.owner!=claim->owner && !strcmp(c.tx,claim->tx)) return true;
    sqlite3_stmt *q=NULL;
    const char *sql="SELECT EXISTS(SELECT 1 FROM ledger p LEFT JOIN payment_note m ON m.id=p.id AND m.rev=p.rev WHERE p.op IN (1,2) "
        "AND instr(upper(coalesce(" EDITED("reference") ",m.reference,'')),?1)>0 "
        "AND NOT EXISTS(SELECT 1 FROM ledger n WHERE n.id=p.id AND n.rev=p.rev+1 AND n.op IN (2,3)))";
    bool found=!sqlite3_prepare_v2(db,sql,-1,&q,NULL) && !sqlite3_bind_text(q,1,claim->tx,-1,SQLITE_STATIC) &&
        sqlite3_step(q)==SQLITE_ROW && sqlite3_column_int(q,0);
    sqlite3_finalize(q);
    return found;
}

static size_t list(sqlite3 *db,int64_t after,unsigned char *out,int today)
{
    Claim c={.owner=after};
    Entry e;
    Profile p;
    memset(out,0,TOLD_REPLY);
    put(out+3,4,(unsigned)today);
    unsigned char *row=out+7;
    while (!claim_next(c.owner,&c)) {
        if (!waits(db,&c,&e,&p)) continue;
        if (out[1]==TOLD_ROWS) { out[2]=1; break; }
        int64_t due=0;
        if (billing_total(&e.account,c.day<today ? c.day : today,1,&due)) due=0;
        unsigned char *at=row;
        at=put(at,8,(uint64_t)c.owner);
        at=put(at,8,(uint64_t)c.revision);
        at=put(at,8,(uint64_t)c.at);
        at=put(at,4,(unsigned)c.day);
        at=put(at,4,(uint64_t)c.amount);
        at=put(at,8,(uint64_t)due);
        *at++=(unsigned char)((billing_state(&e.account.plan,today)==GRACE)|(billing_promised(&e.account.plan) || billing_periods(&e.account,today)>1)<<1|repeated(db,&c)<<2);
        *at++=c.refused==today ? (unsigned char)c.refusals : 0;
        memcpy(at,p.name,strlen(p.name));
        memcpy(at+128,c.name,strlen(c.name));
        memcpy(at+248,c.last,4);
        at[252]=(unsigned char)c.method;
        memcpy(at+253,c.tx,strlen(c.tx));
        row+=TOLD_ROW;
        out[1]++;
    }
    return TOLD_REPLY;
}

static size_t save(QrDraft *d,const unsigned char *in,size_t size,unsigned char *out,int64_t now,bool room)
{
    size_t offset=(size_t)in[0]<<8|in[1],part=size-3;
    PayQr q;
    if (!offset) *d=(QrDraft){.started=now};
    if (offset!=d->used || part>sizeof d->data-d->used || now<d->started || now-d->started>=120) {
        *d=(QrDraft){0};
        return 1;
    }
    memcpy(d->data+offset,in+3,part);
    d->used+=part;
    if (in[2]) {
        bool ok=d->used==sizeof d->data && payqr_decode(d->data,&q);
        *d=(QrDraft){0};
        if (!ok) return 1;
        int guard=room ? store_guard(3000) : -1;
        int rc=guard<0 ? DB_ERROR : payqr_save(&q);
        if (guard>=0) close(guard);
        if (rc) { out[0]=STATUS_STORAGE; return 1; }
    }
    out[0]=0;
    out[1]=1;
    return 2;
}

size_t told_request(QrDraft *draft,Admin *admin,sqlite3 *db,const unsigned char *in,size_t n,unsigned char *out,
                    int64_t now,int today,bool room)
{
    out[0]=4;
    if (n<66) return 1;
    size_t size=n-66;
    Ticket t;
    memcpy(&t,in+2,sizeof t);
    bool allowed=admin_authorized(admin,&t,now);
    OPENSSL_cleanse(&t,sizeof t);
    if (!allowed) { out[0]=2; return 1; }
    const unsigned char op=in[1];
    in+=66;
    if (op==QR_READ) {
        PayQr q;
        if (size!=1 || *in!=1) return 1;
        (void)payqr_read(&q); /* a file that cannot be used shows as empty and is replaced by the next save */
        memset(out,0,QR_REPLY);
        payqr_encode(&q,out+1);
        return QR_REPLY;
    }
    if (op==QR_SAVE) return size<4 || size>3+QR_PART || in[2]>1 ? 1 : save(draft,in,size,out,now,room);
    if (op==TOLD_LIST) return size!=8 || number(in)<0 ? 1 : list(db,number(in),out,today);
    if (op!=TOLD_REFUSE || size!=24 || number(in)<=0 || number(in+8)<0 || number(in+16)<0) return 1;
    int guard=room ? store_guard(3000) : -1;
    int rc=guard<0 ? DB_ERROR : claim_refuse(number(in),number(in+8),number(in+16),today);
    if (guard>=0) close(guard);
    if (rc==DB_ERROR) { out[0]=STATUS_STORAGE; return 1; }
    out[0]=0;
    out[1]=rc ? 2 : 1;
    return 2;
}
