#define _GNU_SOURCE
#include "desk.h"
#include "json.h"
#include "../panel/panel.h"
#include <inttypes.h>
#include <openssl/crypto.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define N PRId64
static Stay key;
static bool keyed;
static char cookie[96],csrf[65],*reply;
static size_t reply_size;

static void hex(char *out,const uint8_t *in,size_t n)
{
    for (size_t i=0;i<n;i++) sprintf(out+2*i,"%02x",in[i]);
}

void desk_key(const Stay *k)
{
    OPENSSL_cleanse(&key,sizeof key);
    OPENSSL_cleanse(cookie,sizeof cookie);
    OPENSSL_cleanse(csrf,sizeof csrf);
    if ((keyed=k!=NULL)) key=*k;
}

/* A new session, or why there is none. */
static int enter(void)
{
    uint8_t packet[2+sizeof key]={1,BOT_OPEN},ticket[66];
    if (!keyed) return LOCKED;
    memcpy(packet+2,&key,sizeof key);
    ssize_t n=panel_exchange(packet,sizeof packet,ticket,sizeof ticket);
    OPENSSL_cleanse(packet,sizeof packet);
    bool ok=n==65 && !ticket[0];
    if (ok) {
        strcpy(cookie,"__Host-kahaf=");
        hex(cookie+strlen(cookie),ticket+1,32);
        hex(csrf,ticket+33,32);
    }
    bool refused=n==1 && ticket[0]==2;
    OPENSSL_cleanse(ticket,sizeof ticket);
    return ok ? DONE : refused ? LOCKED : LOST;
}

int desk_link(const char code[BOT_CODE],int64_t account,const char *name,int *result)
{
    uint8_t packet[2+sizeof key+BOT_CODE+8+BOT_NAME]={1,BOT_TAKE},out[3],*p=packet+2;
    if (!keyed) return LOCKED;
    memcpy(p,&key,sizeof key);
    p+=sizeof key;
    memcpy(p,code,BOT_CODE);
    p+=BOT_CODE;
    for (int i=0;i<8;i++) p[i]=(uint8_t)(account>>(56-8*i));
    strncpy((char *)p+8,name,BOT_NAME-1);
    ssize_t n=panel_exchange(packet,sizeof packet,out,sizeof out);
    OPENSSL_cleanse(packet,sizeof packet);
    if (n==1 && out[0]==2) return LOCKED;
    if (n!=2 || out[0]) return LOST;
    *result=out[1];
    return DONE;
}

static int once(const char *route,const char *text,const char **json)
{
    char body[TRANSFER_LIMIT+2];
    size_t n=strlen(text);
    if (n>TRANSFER_LIMIT) return REFUSED;
    memcpy(body,text,n+1);
    free(reply);
    reply=NULL;
    FILE *out=open_memstream(&reply,&reply_size);
    if (!out) return LOST;
    panel_request(out,route,cookie,csrf,body,n);
    if (fclose(out) || !reply || strncmp(reply,"HTTP/1.1 ",9)) return LOST;
    char *start=strstr(reply,"\r\n\r\n");
    int status=atoi(reply+9);
    if (!start || !(*json=json_open(start+4))) return LOST;
    return status;
}

/* One question. A session that ended is opened once more: the worker refused
 * before it did anything, so nothing can happen twice. */
__attribute__((format(printf,3,4))) static int ask(const char **json,const char *route,const char *format,...)
{
    char body[TRANSFER_LIMIT+1];
    va_list args;
    va_start(args,format);
    int n=vsnprintf(body,sizeof body,format,args);
    va_end(args);
    if (n<=0 || n>=(int)sizeof body) return REFUSED;
    int status=*csrf ? once(route,body,json) : LOCKED;
    if (status==LOCKED && (status=enter())==DONE) status=once(route,body,json);
    return status;
}

static bool number(const char *json,const char *name,int64_t *out) { return json_number(json_get(json,name),out); }

static bool day(const char *json,const char *name,int *out)
{
    int64_t v;
    if (!number(json,name,&v) || v<0 || v>99991231) return false;
    *out=(int)v;
    return true;
}

/* The bytes of a reply of the kind {"frame":"hex"}, exactly so many. */
static bool frame(const char *json,uint8_t *out,size_t size)
{
    const char *p=json_get(json,"frame");
    static const char digits[]="0123456789abcdef";
    if (!p || *p++!='"') return false;
    for (size_t i=0;i<2*size;i++) {
        const char *at=strchr(digits,p[i]);
        if (!p[i] || !at) return false;
        int v=(int)(at-digits);
        out[i/2]=(uint8_t)(i%2 ? out[i/2]|v : v<<4);
    }
    return p[2*size]=='"';
}

static int64_t field(const uint8_t *p,int bytes)
{
    uint64_t v=0;
    while (bytes--) v=v<<8|*p++;
    return v>INT64_MAX ? -1 : (int64_t)v;
}

static void words(char *out,const uint8_t *in,size_t n)
{
    memcpy(out,in,n);
    out[n]=0;
}

static bool token_text(const char *json,char out[TOKEN_HEX])
{
    return json_text(json_get(json,"approval"),out,TOKEN_HEX) && strlen(out)==TOKEN_HEX-1;
}

int desk_next(int64_t after,Person *p)
{
    const char *j;
    int rc=ask(&j,"/api/customers","%" N,after);
    if (rc!=DONE) return rc;
    if (*j=='n') return GONE;
    return number(j,"id",&p->id) && number(j,"devices",&p->devices) && number(j,"cap",&p->cap) && number(j,"fee",&p->fee) &&
        day(j,"end",&p->end) && json_text(json_get(j,"state"),p->state,sizeof p->state) &&
        json_text(json_get(j,"name"),p->name,sizeof p->name) && json_text(json_get(j,"phone"),p->phone,sizeof p->phone) &&
        p->id>after ? DONE : LOST;
}

int desk_person(int64_t id,Person *p)
{
    if (id<1) return GONE;
    int rc=desk_next(id-1,p);
    return rc==DONE && p->id!=id ? GONE : rc;
}

int desk_profile(int64_t id,Details *p)
{
    const char *j;
    int64_t cap;
    int rc=ask(&j,"/api/profile","%" N,id);
    if (rc!=DONE) return rc;
    if (!number(j,"version",&p->version) || !number(j,"cap",&cap) || cap<0 || cap>UNLIMITED || !day(j,"today",&p->today) ||
        !json_text(json_get(j,"name"),p->name,sizeof p->name) || !json_text(json_get(j,"phone"),p->phone,sizeof p->phone)) return LOST;
    p->cap=cap==UNLIMITED ? 0 : (int)cap;
    return DONE;
}

int desk_terms(int64_t id,Terms *t)
{
    const char *j;
    int64_t blocked,forced;
    int rc=ask(&j,"/api/plan","%" N,id);
    if (rc!=DONE) return rc;
    if (!number(j,"version",&t->version) || !number(j,"revision",&t->revision) || !number(j,"fee",&t->fee) ||
        !number(j,"credit",&t->credit) || !number(j,"end",&t->end) || !number(j,"graceCode",&t->grace) ||
        !number(j,"blocked",&blocked) || !number(j,"forced",&forced)) return LOST;
    t->grace--;
    t->blocked=blocked;
    t->forced=forced;
    return DONE;
}

int desk_speed(int64_t id,Speed *s)
{
    const char *j;
    int rc=ask(&j,"/api/rates","%" N,id);
    return rc!=DONE ? rc : number(j,"version",&s->version) && number(j,"revision",&s->revision) &&
        number(j,"down",&s->down) && number(j,"up",&s->up) && number(j,"priority",&s->priority) ? DONE : LOST;
}

static int review(int rc,const char *j,int64_t expected,char token[TOKEN_HEX],int64_t *owner)
{
    int64_t id;
    if (rc!=DONE) return rc;
    if (!number(j,"owner",&id) || (expected && id!=expected) || !token_text(j,token)) return LOST;
    if (owner) *owner=id;
    return DONE;
}

int desk_review_person(int64_t id,int64_t version,int64_t cap,int64_t fee,int end,int64_t grace,
                       const char *phone,const char *name,char token[TOKEN_HEX],int64_t *owner)
{
    const char *j=NULL;
    int rc=ask(&j,"/api/customer-review","%" N ",%" N ",%" N ",%" N ",%d,%" N ",%s,%s",id,version,cap,fee,end,grace,phone,name);
    return review(rc,j,id,token,owner);
}

int desk_review_terms(int64_t id,const Terms *t,char token[TOKEN_HEX])
{
    const char *j=NULL;
    int rc=ask(&j,"/api/plan-review","%" N ",%" N ",%" N ",%" N ",%" N ",%" N ",%d,%d",id,t->version,t->revision,t->fee,t->end,
        t->fee ? t->grace+1 : 6,t->blocked,t->forced);
    return review(rc,j,id,token,NULL);
}

int desk_review_speed(int64_t id,const Speed *s,char token[TOKEN_HEX])
{
    const char *j=NULL;
    int rc=ask(&j,"/api/rates-review","%" N ",%" N ",%" N ",%" N ",%" N ",%" N,id,s->version,s->revision,s->down,s->up,s->priority);
    return review(rc,j,id,token,NULL);
}

int desk_review_device(int64_t id,int64_t version,int64_t device,const char *old,const char *next,char token[TOKEN_HEX])
{
    const char *j=NULL;
    int rc=ask(&j,"/api/device-review","%" N ",%" N ",%" N ",%s,%s",id,version,device,old,next);
    return review(rc,j,id,token,NULL);
}

int desk_save(int64_t id,const char *token)
{
    const char *j;
    int64_t owner;
    int rc=ask(&j,"/api/customer-confirm","%" N ",%s",id,token);
    return rc!=DONE ? rc : number(j,"owner",&owner) && owner==id ? DONE : LOST;
}

int desk_quote(int64_t id,int64_t value,bool whole,bool waive,Quote *q)
{
    const char *j;
    int rc=ask(&j,"/api/quote","%" N ",%" N ",%s,%s",id,value,whole ? "months" : "amount",waive ? "auto" : "daily");
    return rc!=DONE ? rc : number(j,"revision",&q->revision) && number(j,"amount",&q->amount) && number(j,"months",&q->months) &&
        number(j,"fee",&q->fee) && number(j,"credit",&q->credit) && day(j,"end",&q->end) ? DONE : LOST;
}

static bool entry(const char *j,Booking *e)
{
    *e->token=0;
    return number(j,"revision",&e->revision) && number(j,"op",&e->op) && number(j,"amount",&e->amount) && number(j,"months",&e->months) &&
        number(j,"fee",&e->fee) && number(j,"credit",&e->credit) && number(j,"base",&e->base) && day(j,"day",&e->day) && day(j,"end",&e->end);
}

int desk_entry(int64_t id,int64_t before,Booking *e)
{
    const char *j;
    int rc=ask(&j,"/api/billing","%" N ",%" N,id,before);
    return rc!=DONE ? rc : entry(j,e) ? DONE : LOST;
}

int desk_note(int64_t id,int64_t revision,char method[8],char reference[REFERENCE_MOST+1])
{
    const char *j;
    int rc=ask(&j,"/api/note","%" N ",%" N,id,revision);
    return rc!=DONE ? rc : json_text(json_get(j,"method"),method,8) && json_text(json_get(j,"reference"),reference,REFERENCE_MOST+1) ? DONE : LOST;
}

int desk_review_payment(int64_t id,int64_t revision,int64_t amount,int op,bool waive,const char *method,
                        const char *reference,Booking *e)
{
    static const char *const names[]={"","pay","correct","undo"};
    const char *j=NULL;
    int rc=op==UNDO ? ask(&j,"/api/review","%" N ",%" N ",0,undo,auto",id,revision) :
        ask(&j,"/api/review","%" N ",%" N ",%" N ",%s,%s,%s,%s",id,revision,amount,names[op],waive ? "auto" : "daily",method,reference);
    return rc!=DONE ? rc : entry(j,e) && token_text(j,e->token) ? DONE : LOST;
}

int desk_save_payment(int64_t id,const Booking *r,Booking *e)
{
    const char *j;
    int rc=ask(&j,"/api/confirm","%" N ",%s",id,r->token);
    if (rc!=DONE) return rc;
    return entry(j,e) && e->revision==r->revision && e->op==r->op && e->amount==r->amount && e->months==r->months &&
        e->credit==r->credit && e->end==r->end && e->day==r->day ? DONE : LOST;
}

int desk_later(int64_t id,int64_t revision,int until,Later *l)
{
    const char *j;
    uint8_t f[46];
    int rc=ask(&j,"/api/postpone","%016" PRIx64 "%016" PRIx64 "%08x",(uint64_t)id,(uint64_t)revision,(unsigned)until);
    if (rc!=DONE) return rc;
    if (!frame(j,f,sizeof f)) return LOST;
    hex(l->token,f,16);
    l->end=(int)field(f+16,4);
    l->last=(int)field(f+20,4);
    l->months=f[24];
    l->due=field(f+25,8);
    l->from=(int)field(f+33,4);
    l->then=field(f+37,8);
    l->anchor=f[45];
    return DONE;
}

int desk_promise(int64_t id,Promise *p)
{
    const char *j;
    uint8_t f[1610];
    int rc=ask(&j,"/api/postponed","%016" PRIx64,(uint64_t)(id-1));
    if (rc!=DONE) return rc;
    if (!frame(j,f,sizeof f)) return LOST;
    if (!f[0] || field(f+6,8)!=id) return GONE;
    *p=(Promise){.id=id,.revision=field(f+14,8),.fee=field(f+22,8),.due=field(f+30,8),.end=(int)field(f+38,4),
        .last=(int)field(f+42,4),.months=f[46],.anchor=f[47],.on=f[48]};
    return DONE;
}

/* A customer who did not say how: the code takes money from every app. */
const char *desk_way(int method)
{
    static const char *const names[]={"Other","Cash","bKash","Nagad","Bank","Other"};
    return names[method>=0 && method<=5 ? method : 0];
}

int desk_claim(int64_t after,Report *c,int *left)
{
    const char *j;
    uint8_t f[1601],*r=f+6;
    int rc=ask(&j,"/api/claims","%016" PRIx64,(uint64_t)after);
    if (rc!=DONE) return rc;
    if (!frame(j,f,sizeof f) || f[0]>5) return LOST;
    if (left) *left=f[0] ? f[0]-1+(f[1] ? 1 : 0) : 0;
    if (!f[0]) return GONE;
    *c=(Report){.owner=field(r,8),.revision=field(r+8,8),.at=field(r+16,8),.day=(int)field(r+24,4),.amount=field(r+28,4),
        .due=field(r+32,8),.grace=r[40]&1,.later=r[40]&2,.repeated=r[40]&4,.refusals=r[41]};
    words(c->customer,r+42,NAME_MOST);
    words(c->name,r+170,120);
    words(c->last,r+290,4);
    c->method=r[294];
    words(c->tx,r+295,24);
    return c->owner>after ? DONE : LOST;
}

int desk_refuse(const Report *c,bool *known)
{
    const char *j;
    uint8_t f;
    int rc=ask(&j,"/api/claim-refuse","%016" PRIx64 "%016" PRIx64 "%016" PRIx64,(uint64_t)c->owner,(uint64_t)c->revision,(uint64_t)c->at);
    if (rc!=DONE) return rc;
    if (!frame(j,&f,1) || f<1 || f>2) return LOST;
    *known=f==1;
    return DONE;
}

int desk_device(int64_t owner,int64_t after,Device *d)
{
    const char *j;
    int rc=ask(&j,"/api/devices","%" N ",%" N,owner,after);
    if (rc!=DONE) return rc;
    if (*j=='n') return GONE;
    return number(j,"id",&d->id) && d->id>after && json_text(json_get(j,"mac"),d->mac,sizeof d->mac) && strlen(d->mac)==12 ? DONE : LOST;
}

static void address(char out[13],const uint8_t *mac)
{
    for (int i=0;i<MAC_SIZE;i++) sprintf(out+2*i,"%02X",mac[i]);
}

int desk_near(Near *out,int most,int *count)
{
    uint8_t f[1610],last[MAC_SIZE]={0};
    *count=0;
    for (int page=0;page<24;page++) {
        const char *j;
        char from[13];
        hex(from,last,MAC_SIZE);
        int rc=ask(&j,"/api/nearby","%s",from);
        if (rc!=DONE) return rc;
        if (!frame(j,f,sizeof f) || f[1]>24) return LOST;
        if (f[0]!=1) return LOST;
        for (int i=0;i<f[1];i++) {
            const uint8_t *r=f+2+67*i;
            if (memcmp(r,last,MAC_SIZE)<=0) return LOST;
            memcpy(last,r,MAC_SIZE);
            if (*count==most) return DONE;
            Near *n=out+(*count)++;
            address(n->mac,r);
            n->state=r[6];
            n->owner=field(r+11,8);
            words(n->name,r+19,NICK-1);
        }
        if (f[1]<24) break;
    }
    return DONE;
}

int desk_seen(int64_t owner,Seen *out,int most,int *count)
{
    uint8_t f[1058],last[MAC_SIZE]={0};
    *count=0;
    for (int page=0;page<200;page++) {
        const char *j;
        char from[13];
        hex(from,last,MAC_SIZE);
        int rc=ask(&j,"/api/seen","%s",from);
        if (rc!=DONE) return rc;
        if (!frame(j,f,sizeof f) || f[1]>48) return LOST;
        for (int i=0;i<f[1];i++) {
            const uint8_t *r=f+2+22*i;
            if (memcmp(r,last,MAC_SIZE)<=0) return LOST;
            memcpy(last,r,MAC_SIZE);
            if (field(r+6,8)!=owner) continue;
            if (*count==most) return DONE;
            Seen *s=out+(*count)++;
            address(s->mac,r);
            s->age=field(r+14,4)==UINT32_MAX ? -1 : field(r+14,4);
            s->day=(int)field(r+18,4);
        }
        if (f[1]<48) break;
    }
    return DONE;
}

static bool used(const char *j,Used *u)
{
    return number(j,"first",&u->first) && number(j,"last",&u->last) && number(j,"elapsed",&u->elapsed) &&
        number(j,"recorded",&u->recorded) && number(j,"up",&u->up) && number(j,"down",&u->down) && number(j,"total",&u->total);
}

int desk_usage(int64_t owner,bool devices,int period,int back,char token[TOKEN_HEX],Used *sum,UsedRow rows[3],int *count)
{
    const char *j,*all;
    int rc=ask(&j,"/api/usage","%s,%" N ",0,%d,%d,%s",devices ? "devices" : "chart",owner,period,back,token);
    if (rc!=DONE) return rc;
    if (!used(json_get(j,"summary"),sum) || !(all=json_get(j,"rows")) || !json_text(json_get(j,"next"),token,TOKEN_HEX)) return LOST;
    for (*count=0;*count<3;(*count)++) {
        const char *row=json_item(all,*count);
        if (!row) break;
        if (!number(row,"id",&rows[*count].id) || !used(json_get(row,"usage"),&rows[*count].used)) return LOST;
    }
    return DONE;
}

int desk_codes(int64_t owner,char code[7])
{
    const char *j;
    uint8_t f[1402];
    *code=0;
    int rc=ask(&j,"/api/guest-codes","%016" PRIx64,(uint64_t)(owner-1));
    if (rc!=DONE) return rc;
    if (!frame(j,f,sizeof f)) return LOST;
    if (f[0] && field(f+2,8)==owner) words(code,f+10,6);
    return DONE;
}

int desk_code(int64_t owner,const char *code,int *result)
{
    const char *j;
    uint8_t text[6]={0},f;
    char h[13];
    memcpy(text,code,strnlen(code,sizeof text));
    hex(h,text,sizeof text);
    int rc=ask(&j,"/api/guest-code","%016" PRIx64 "%s",(uint64_t)owner,h);
    if (rc!=DONE) return rc;
    if (!frame(j,&f,1)) return LOST;
    *result=f;
    return DONE;
}

int desk_close(int64_t owner,int64_t version,Closing *c)
{
    const char *j;
    uint8_t f[53];
    int rc=ask(&j,"/api/record-customer","%016" PRIx64 "%016" PRIx64,(uint64_t)owner,(uint64_t)version);
    if (rc!=DONE) return rc;
    if (!frame(j,f,sizeof f)) return LOST;
    hex(c->token,f,16);
    c->devices=(int)field(f+16,4);
    c->receipts=(int)field(f+20,4);
    c->end=(int)field(f+24,4);
    c->credit=field(f+28,8);
    c->taka=field(f+36,8);
    c->copy=f[44];
    return DONE;
}

int desk_closed(const char *token)
{
    const char *j;
    uint8_t f[5];
    int rc=ask(&j,"/api/record-delete","%s",token);
    return rc!=DONE ? rc : frame(j,f,sizeof f) ? DONE : LOST;
}
