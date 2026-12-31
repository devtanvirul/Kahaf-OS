#include "claims.h"
#include "../backend/storage.h"
#include "payment_note.h"
#include "payqr.h"
#include <stdlib.h>
#include <string.h>

#define FILE_NAME "payclaims"
/* The file of an earlier package ends its rows after the last digits. */
enum { FORMER=8*4+4+1+1+4+CLAIM_NAME+4, ROW=FORMER+1+CLAIM_TX, WHOLE=4+CLAIMS_MAX*ROW };
static const unsigned char mark[4]={'K','P','C',2};
typedef struct { size_t count; Claim rows[CLAIMS_MAX]; } Claims;

static int64_t take(const unsigned char **p,int size)
{
    uint64_t n=0;
    while (size--) n=n<<8|*(*p)++;
    return n>INT64_MAX ? -1 : (int64_t)n;
}

static void give(unsigned char **p,int size,int64_t value)
{
    for (int i=size;i--;value>>=8) (*p)[i]=(unsigned char)value;
    *p+=size;
}

bool claim_valid(const Claim *c)
{
    return c && c->owner>0 && c->revision>=0 && c->amount>0 && c->amount<=CLAIM_MOST && c->at>0 && c->day>=20000101 &&
        c->day<=99991231 && (c->state==CLAIM_WAITS || c->state==CLAIM_REFUSED) && c->refusals>=0 && c->refusals<=255 &&
        c->refused>=0 && c->refused<=99991231 && *c->name && panel_text(c->name,sizeof c->name,CLAIM_LETTERS) &&
        strlen(c->last)==4 && strspn(c->last,"0123456789")==4 &&
        c->method>=0 && c->method<=5 && memchr(c->tx,0,sizeof c->tx) &&
        strspn(c->tx,"0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ")==strlen(c->tx);
}

/* Rows come in order of the owner. */
static Claims *load(void)
{
    Claims *all=calloc(1,sizeof *all);
    unsigned char *data=all ? malloc(WHOLE+1) : NULL;
    if (!data) { free(all); return NULL; }
    long size=private_read(FILE_NAME,data,WHOLE+1);
    const unsigned char *p=data+sizeof mark;
    const long row=size>=(long)sizeof mark && data[3]==1 ? FORMER : ROW;
    if (size>=(long)sizeof mark && !memcmp(data,mark,3) && (data[3]==1 || data[3]==mark[3]) && !((size-(long)sizeof mark)%row)) {
        size_t count=(size_t)((size-(long)sizeof mark)/row);
        if (count>CLAIMS_MAX) count=0;
        for (size_t i=0;i<count;i++) {
            Claim c={0};
            c.owner=take(&p,8);
            c.revision=take(&p,8);
            c.amount=take(&p,8);
            c.at=take(&p,8);
            c.day=(int)(take(&p,4)&INT32_MAX);
            c.state=(enum ClaimState)take(&p,1);
            c.refusals=(int)take(&p,1);
            c.refused=(int)(take(&p,4)&INT32_MAX);
            memcpy(c.name,p,CLAIM_NAME);
            p+=CLAIM_NAME;
            memcpy(c.last,p,4);
            p+=4;
            if (row==ROW) {
                c.method=(int)take(&p,1);
                memcpy(c.tx,p,CLAIM_TX);
                p+=CLAIM_TX;
            }
            if (!claim_valid(&c) || (i && all->rows[i-1].owner>=c.owner)) { all->count=0; break; }
            all->rows[all->count++]=c;
        }
    }
    free(data);
    return all;
}

static int save(const Claims *all)
{
    size_t size=sizeof mark+all->count*ROW;
    unsigned char *data=calloc(1,size),*p=data;
    if (!data) return DB_ERROR;
    memcpy(p,mark,sizeof mark);
    p+=sizeof mark;
    for (size_t i=0;i<all->count;i++) {
        const Claim *c=&all->rows[i];
        give(&p,8,c->owner);
        give(&p,8,c->revision);
        give(&p,8,c->amount);
        give(&p,8,c->at);
        give(&p,4,c->day);
        give(&p,1,c->state);
        give(&p,1,c->refusals);
        give(&p,4,c->refused);
        memcpy(p,c->name,strlen(c->name));
        p+=CLAIM_NAME;
        memcpy(p,c->last,4);
        p+=4;
        give(&p,1,c->method);
        memcpy(p,c->tx,strlen(c->tx));
        p+=CLAIM_TX;
    }
    bool ok=private_write(FILE_NAME,"payclaims.new",data,size);
    free(data);
    return ok ? OK : DB_ERROR;
}

int claim_next(int64_t after,Claim *out)
{
    Claims *all=load();
    int rc=all ? MISSING : DB_ERROR;
    for (size_t i=0;all && i<all->count;i++) if (all->rows[i].owner>after) { *out=all->rows[i]; rc=OK; break; }
    free(all);
    return rc;
}

int claim_read(int64_t owner,Claim *out)
{
    Claim c;
    int rc=claim_next(owner-1,&c);
    if (!rc && c.owner!=owner) rc=MISSING;
    if (!rc) *out=c;
    return rc;
}

bool claim_open(const Claim *c,int64_t revision) { return c->state==CLAIM_WAITS && c->revision==revision; }
bool claim_spent(const Claim *c,int day) { return c->refused==day && c->refusals>=CLAIM_REFUSALS; }

static void drop(Claims *all,size_t at)
{
    all->count--;
    memmove(all->rows+at,all->rows+at+1,(all->count-at)*sizeof *all->rows);
}

int claim_add(const Claim *claim)
{
    if (!claim_valid(claim) || claim->state!=CLAIM_WAITS) return BAD_INPUT;
    Claims *all=load();
    if (!all) return DB_ERROR;
    Claim next=*claim;
    int rc=OK;
    next.refusals=next.refused=0;
    for (size_t i=all->count;i--;) {
        const Claim *old=&all->rows[i];
        if (old->owner==next.owner) {
            if (claim_open(old,next.revision)) rc=EXISTS;
            else if (claim_spent(old,next.day)) rc=RANGE_ERROR;
            next.refusals=old->refusals;
            next.refused=old->refused;
        } else if (old->at>=next.at-(int64_t)CLAIM_DAYS*86400) continue;
        if (!rc) drop(all,i);
    }
    if (!rc && all->count==CLAIMS_MAX) {
        size_t oldest=0;
        for (size_t i=1;i<all->count;i++) if (all->rows[i].at<all->rows[oldest].at) oldest=i;
        drop(all,oldest);
    }
    if (!rc) {
        size_t at=0;
        while (at<all->count && all->rows[at].owner<next.owner) at++;
        memmove(all->rows+at+1,all->rows+at,(all->count-at)*sizeof *all->rows);
        all->rows[at]=next;
        all->count++;
        rc=save(all);
    }
    free(all);
    return rc;
}

int claim_refuse(int64_t owner,int64_t revision,int64_t at,int day)
{
    Claims *all=load();
    int rc=all ? MISSING : DB_ERROR;
    for (size_t i=0;all && i<all->count;i++) {
        Claim *c=&all->rows[i];
        if (c->owner!=owner) continue;
        if (!claim_open(c,revision) || c->at!=at) { rc=STALE; break; }
        c->state=CLAIM_REFUSED;
        c->refusals=c->refused==day ? c->refusals+1 : 1;
        c->refused=day;
        rc=save(all);
        break;
    }
    free(all);
    return rc;
}
