#define _POSIX_C_SOURCE 200809L
#include "extra.h"
#include "guard.h"
#include "payment_note.h"
#include "payqr.h"
#include <openssl/crypto.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

enum { STATUS_STORAGE=7, AGAIN=600, WRITE_EVERY=1800 };
#define LOG_NAME "conflicts"
static const unsigned char mark[4]={'K','C','F',1};

static int64_t number(const unsigned char *p,int size)
{
    uint64_t n=0;
    while (size--) n=n<<8|*p++;
    return n>INT64_MAX ? -1 : (int64_t)n;
}

static unsigned char *put(unsigned char *p,int size,uint64_t value)
{
    for (int i=size;i--;value>>=8) p[i]=(unsigned char)value;
    return p+size;
}

static bool date(int day) { return day>=20000101 && day<=21991231 && day%100>=1 && day%100<=31 && day/100%100>=1 && day/100%100<=12; }

int extra_sweep(sqlite3 *db)
{
    return sqlite3_exec(db,"PRAGMA secure_delete=ON;DELETE FROM customer_card WHERE id NOT IN (SELECT id FROM customer WHERE retired=0)",
                        NULL,NULL,NULL) ? DB_ERROR : OK;
}

int extra_expected(sqlite3 *db,int day,int64_t *fees,int *accounts)
{
    sqlite3_stmt *q=NULL;
    const char *sql="SELECT coalesce(sum(l.fee),0),count(*) FROM customer c JOIN ledger l ON l.id=c.id AND l.rev="
        "(SELECT max(n.rev) FROM ledger n WHERE n.id=c.id AND n.day<=?1) WHERE l.fee>0 AND l.blocked=0 AND "
        "(c.retired=0 OR c.day>?1)";
    if (sqlite3_prepare_v2(db,sql,-1,&q,NULL)) return DB_ERROR;
    bool ok=!sqlite3_bind_int(q,1,day) && sqlite3_step(q)==SQLITE_ROW;
    if (ok) {
        *fees=sqlite3_column_int64(q,0);
        *accounts=sqlite3_column_int(q,1);
    }
    return sqlite3_finalize(q) || !ok ? DB_ERROR : OK;
}

/* A text of the panel without control characters. A note may have lines. */
static bool take(const unsigned char **p,size_t size,size_t most,char *out,bool lines)
{
    char flat[CARD_NOTE+1];
    if (size>most || memchr(*p,0,size)) return false;
    memcpy(out,*p,size);
    out[size]=0;
    *p+=size;
    for (size_t i=0;i<=size;i++) flat[i]=lines && out[i]=='\n' ? ' ' : out[i];
    return panel_text(flat,size+1,(int)most);
}

static int64_t newest(sqlite3 *db,const char *sql,int64_t id,int64_t rev)
{
    sqlite3_stmt *q=NULL;
    int64_t seq=-1;
    if (sqlite3_prepare_v2(db,sql,-1,&q,NULL)) return -1;
    if (!sqlite3_bind_int64(q,1,id) && (rev<0 || !sqlite3_bind_int64(q,2,rev)) && sqlite3_step(q)==SQLITE_ROW) seq=sqlite3_column_int64(q,0);
    return sqlite3_finalize(q) ? -1 : seq;
}

/* One statement, so a change that came in between is refused by the caller's
 * check: this process is the only writer. */
static int insert(sqlite3 *db,const char *sql,const int64_t *values,int count,const char *const *texts,int words)
{
    sqlite3_stmt *q=NULL;
    if (sqlite3_prepare_v2(db,sql,-1,&q,NULL)) return DB_ERROR;
    bool ok=true;
    for (int i=0;i<count;i++) ok=ok && !sqlite3_bind_int64(q,i+1,values[i]);
    for (int i=0;i<words;i++) ok=ok && !sqlite3_bind_text(q,count+i+1,texts[i],-1,SQLITE_STATIC);
    ok=ok && sqlite3_step(q)==SQLITE_DONE;
    return sqlite3_finalize(q) || !ok ? DB_ERROR : OK;
}

static int save_card(sqlite3 *db,const unsigned char *p,size_t size,int today)
{
    enum { HEAD=8+8+1+3+2 };
    if (size<HEAD) return BAD_INPUT;
    int64_t id=number(p,8),seq=number(p+8,8);
    int link=p[16];
    size_t a=p[17],b=p[18],c=p[19],d=(size_t)number(p+20,2);
    char team[CARD_SHORT+1],area[CARD_AREA+1],point[CARD_SHORT+1],note[CARD_NOTE+1];
    if (id<=0 || seq<0 || link>4 || size!=HEAD+a+b+c+d) return BAD_INPUT;
    p+=HEAD;
    if (!take(&p,a,CARD_SHORT,team,false) || !take(&p,b,CARD_AREA,area,false) || !take(&p,c,CARD_SHORT,point,false) ||
        !take(&p,d,CARD_NOTE,note,true)) return BAD_INPUT;
    if (newest(db,"SELECT count(*) FROM customer WHERE id=?1 AND retired=0",id,-1)!=1) return MISSING;
    int64_t last=newest(db,"SELECT coalesce(max(seq),0) FROM customer_card WHERE id=?1",id,-1);
    if (last<0) return DB_ERROR;
    if (last!=seq) return STALE;
    const int64_t values[]={id,today,link};
    const char *const texts[]={team,area,point,note};
    if (sqlite3_exec(db,"BEGIN IMMEDIATE",NULL,NULL,NULL)) return DB_ERROR;
    int rc=insert(db,"INSERT INTO customer_card(id,day,link,team,area,point,note) VALUES(?,?,?,?,?,?,?)",values,3,texts,4);
    /* Ten versions for each customer are enough to look back. */
    if (!rc) rc=insert(db,"DELETE FROM customer_card WHERE id=?1 AND seq NOT IN (SELECT seq FROM customer_card WHERE id=?1 ORDER BY seq DESC LIMIT 10)",values,1,NULL,0);
    if (!rc && sqlite3_exec(db,"COMMIT",NULL,NULL,NULL)) rc=DB_ERROR;
    if (rc) sqlite3_exec(db,"ROLLBACK",NULL,NULL,NULL);
    return rc;
}

static int save_edit(sqlite3 *db,const unsigned char *p,size_t size,int today)
{
    enum { HEAD=8*3+4+3 };
    if (size<HEAD) return BAD_INPUT;
    int64_t id=number(p,8),rev=number(p+8,8),seq=number(p+16,8);
    int day=(int)number(p+24,4),method=p[28];
    size_t a=p[29],b=p[30];
    char reference[NOTE_BYTES+1],reason[CARD_AREA+1];
    if (id<=0 || rev<=0 || seq<0 || !date(day) || day>today || method<1 || method>5 || !b || size!=HEAD+a+b) return BAD_INPUT;
    p+=HEAD;
    if (!take(&p,a,NOTE_BYTES,reference,false) || !take(&p,b,CARD_AREA,reason,false) || !panel_text(reference,sizeof reference,64)) return BAD_INPUT;
    if (newest(db,"SELECT count(*) FROM ledger WHERE id=?1 AND rev=?2 AND op IN (1,2)",id,rev)!=1) return MISSING;
    int64_t last=newest(db,"SELECT coalesce(max(seq),0) FROM receipt_edit WHERE id=?1 AND rev=?2",id,rev);
    if (last<0) return DB_ERROR;
    if (last!=seq) return STALE;
    const int64_t values[]={id,rev,today,day,method};
    const char *const texts[]={reference,reason};
    return insert(db,"INSERT INTO receipt_edit(id,rev,day,paid_day,method,reference,reason) VALUES(?,?,?,?,?,?,?)",values,5,texts,2);
}

static int save_label(sqlite3 *db,const unsigned char *p,size_t size)
{
    char mac[13],name[LABEL_BYTES+1];
    if (size<6 || size>6+LABEL_BYTES) return BAD_INPUT;
    snprintf(mac,sizeof mac,"%02X%02X%02X%02X%02X%02X",p[0],p[1],p[2],p[3],p[4],p[5]);
    p+=6;
    if (!take(&p,size-6,LABEL_BYTES,name,false)) return BAD_INPUT;
    const char *const texts[]={mac,name};
    if (!*name) return insert(db,"DELETE FROM device_label WHERE mac=?1",NULL,0,texts,1);
    return insert(db,"INSERT INTO device_label(mac,name) SELECT ?1,?2 WHERE (SELECT count(*) FROM device_label)<1024 OR "
        "EXISTS(SELECT 1 FROM device_label WHERE mac=?1) ON CONFLICT(mac) DO UPDATE SET name=excluded.name",NULL,0,texts,2);
}

void label_read(sqlite3 *db,const char mac[13],char name[LABEL_BYTES])
{
    sqlite3_stmt *q=NULL;
    if (!sqlite3_prepare_v2(db,"SELECT name FROM device_label WHERE mac=?1",-1,&q,NULL) &&
        !sqlite3_bind_text(q,1,mac,-1,SQLITE_STATIC) && sqlite3_step(q)==SQLITE_ROW) {
        int size=sqlite3_column_bytes(q,0);
        if (size>0 && size<=LABEL_BYTES) {
            memset(name,0,LABEL_BYTES);
            memcpy(name,sqlite3_column_text(q,0),(size_t)size);
        }
    }
    sqlite3_finalize(q);
}

static size_t save(TextDraft *d,sqlite3 *db,const unsigned char *in,size_t size,unsigned char *out,int64_t now,int today,bool room)
{
    size_t offset=(size_t)number(in,2),part=size-3;
    if (!offset) *d=(TextDraft){.started=now};
    if (offset!=d->used || part>sizeof d->data-d->used || now<d->started || now-d->started>=120) {
        *d=(TextDraft){0};
        return 1;
    }
    memcpy(d->data+offset,in+3,part);
    d->used+=part;
    out[1]=1;
    if (in[2]) {
        int rc=!room || note_extra(db) ? DB_ERROR : d->data[0]==1 ? save_card(db,d->data+1,d->used-1,today) :
            d->data[0]==2 ? save_edit(db,d->data+1,d->used-1,today) : d->data[0]==3 ? save_label(db,d->data+1,d->used-1) : BAD_INPUT;
        *d=(TextDraft){0};
        if (rc==DB_ERROR) out[0]=STATUS_STORAGE;
        if (rc && rc!=STALE) return 1;
        if (rc) out[1]=2;
    }
    out[0]=0;
    return 2;
}

static size_t cards(sqlite3 *db,int64_t after,unsigned char *out)
{
    sqlite3_stmt *q=NULL;
    memset(out,0,EXTRA_REPLY);
    out[0]=5;
    if (sqlite3_prepare_v2(db,"SELECT k.id,k.seq,k.day,k.link,k.team,k.area,k.point,k.note FROM customer_card k JOIN customer c ON c.id=k.id "
        "WHERE c.retired=0 AND k.id>?1 AND k.seq=(SELECT max(n.seq) FROM customer_card n WHERE n.id=k.id) ORDER BY k.id",-1,&q,NULL)) return 1;
    int step=sqlite3_bind_int64(q,1,after) ? SQLITE_ERROR : SQLITE_ROW;
    unsigned char *p=out+3;
    while (step==SQLITE_ROW && (step=sqlite3_step(q))==SQLITE_ROW) {
        size_t sizes[4],all=0;
        for (int i=0;i<4;i++) all+=sizes[i]=(size_t)sqlite3_column_bytes(q,4+i);
        if (sizes[0]>CARD_SHORT || sizes[1]>CARD_AREA || sizes[2]>CARD_SHORT || sizes[3]>CARD_NOTE) { step=SQLITE_CORRUPT; break; }
        if (out[1]==255 || p+26+all>out+EXTRA_REPLY) { out[2]=1; step=SQLITE_DONE; break; }
        p=put(p,8,(uint64_t)sqlite3_column_int64(q,0));
        p=put(p,8,(uint64_t)sqlite3_column_int64(q,1));
        p=put(p,4,(uint64_t)sqlite3_column_int(q,2));
        p=put(p,1,(uint64_t)sqlite3_column_int(q,3));
        for (int i=0;i<4;i++) p=put(p,i<3 ? 1 : 2,sizes[i]);
        for (int i=0;i<4;i++) if (sizes[i]) { memcpy(p,sqlite3_column_text(q,4+i),sizes[i]); p+=sizes[i]; }
        out[1]++;
    }
    if (sqlite3_finalize(q) || step!=SQLITE_DONE) return 1;
    out[0]=0;
    return EXTRA_REPLY;
}

static size_t book(sqlite3 *db,const unsigned char *in,unsigned char *out)
{
    int first=(int)number(in,4),last=(int)number(in+4,4),what=in[16];
    int64_t owner=number(in+8,8),day=number(in+17,4),id=number(in+21,8),rev=number(in+29,8);
    if (!date(first) || !date(last) || first>last || owner<0 || what>2 || id<0 || rev<0) return 1;
    if (!day) { day=99999999; id=rev=INT64_MAX; }
    static const char entries[]="SELECT p.id,p.rev,p.day,CASE WHEN p.op IN (1,2) THEN " PAID_DAY " ELSE p.day END AS paid,p.op,"
        "p.op IN (1,2) AND coalesce(n.op IN (2,3),0),"
        "coalesce(" EDITED("method") ",m.method,0),p.months,p.amount,p.credit,p.fee,p.until_day,coalesce(" EDITED("seq") ",0),"
        "coalesce(" EDITED("reference") ",m.reference,''),p.grace FROM ledger p LEFT JOIN ledger n ON n.id=p.id AND n.rev=p.rev+1 "
        "LEFT JOIN payment_note m ON m.id=p.id AND m.rev=p.rev WHERE paid BETWEEN ?1 AND ?2 AND (?3=0 OR p.id=?3) AND (?7 OR p.op IN (1,2)) "
        "AND (p.day,p.id,p.rev)<(?4,?5,?6) ORDER BY p.day DESC,p.id DESC,p.rev DESC";
    static const char changes[]="SELECT owner,version,day,action,coalesce(old_mac,''),coalesce(new_mac,'') FROM audit "
        "WHERE day BETWEEN ?1 AND ?2 AND (?3=0 OR owner=?3) AND (day,owner,version)<(?4,?5,?6) AND ?7 ORDER BY day DESC,owner DESC,version DESC";
    sqlite3_stmt *q=NULL;
    memset(out,0,BOOK_REPLY);
    out[0]=5;
    if (sqlite3_prepare_v2(db,what==2 ? changes : entries,-1,&q,NULL)) return 1;
    int step=sqlite3_bind_int(q,1,first) || sqlite3_bind_int(q,2,last) || sqlite3_bind_int64(q,3,owner) || sqlite3_bind_int64(q,4,day) ||
        sqlite3_bind_int64(q,5,id) || sqlite3_bind_int64(q,6,rev) || sqlite3_bind_int(q,7,what>0) ? SQLITE_ERROR : SQLITE_ROW;
    unsigned char *p=out+3;
    while (step==SQLITE_ROW && (step=sqlite3_step(q))==SQLITE_ROW) {
        size_t text=what==2 ? 0 : (size_t)sqlite3_column_bytes(q,13),size=what==2 ? 45 : 69+text;
        if (text>NOTE_BYTES) { step=SQLITE_CORRUPT; break; }
        if (out[1]==255 || p+size>out+BOOK_REPLY) { out[2]=1; step=SQLITE_DONE; break; }
        for (int i=0;i<(what==2 ? 4 : 13);i++) {
            static const int sizes[]={8,8,4,4,1,1,1,1,8,8,8,4,8};
            p=put(p,what==2 && i==3 ? 1 : sizes[i],(uint64_t)sqlite3_column_int64(q,i));
        }
        if (what==2) {
            for (int i=4;i<6;i++,p+=12) if (sqlite3_column_bytes(q,i)==12) memcpy(p,sqlite3_column_text(q,i),12);
        } else {
            /* "Pay next month" lasts until a day that the owner chose. */
            Plan plan={.end=sqlite3_column_int(q,11),.anchor=1,.grace=sqlite3_column_int(q,14)};
            p=put(p,4,billing_promised(&plan) ? (uint64_t)billing_grace_end(&plan) : 0);
            *p++=(unsigned char)text;
            if (text) memcpy(p,sqlite3_column_text(q,13),text);
            p+=text;
        }
        out[1]++;
    }
    if (sqlite3_finalize(q) || step!=SQLITE_DONE) return 1;
    out[0]=0;
    return BOOK_REPLY;
}

static bool signed_in(Admin *admin,const unsigned char *in,int64_t now)
{
    Ticket t;
    memcpy(&t,in+2,sizeof t);
    bool allowed=admin_authorized(admin,&t,now);
    OPENSSL_cleanse(&t,sizeof t);
    return allowed;
}

size_t extra_request(TextDraft *draft,Admin *admin,sqlite3 *db,const unsigned char *in,size_t n,unsigned char *out,
                     int64_t now,int today,bool room)
{
    out[0]=4;
    if (n<66) return 1;
    if (!signed_in(admin,in,now)) { out[0]=2; return 1; }
    size_t size=n-66;
    const unsigned char op=in[1];
    in+=66;
    if (op==CARD_READ) return size!=8 || number(in,8)<0 ? 1 : cards(db,number(in,8),out);
    if (op==TEXT_SAVE) return size<4 || size>3+TEXT_PART || in[2]>1 ? 1 : save(draft,db,in,size,out,now,today,room);
    return op!=BOOK || size!=37 ? 1 : book(db,in,out);
}

static void load(ConflictLog *log)
{
    enum { ROW=CONFLICT_ROW };
    unsigned char data[4+CONFLICT_MAX*ROW+1];
    long size=private_read(LOG_NAME,data,sizeof data);
    log->loaded=true;
    log->count=0;
    if (size<4 || memcmp(data,mark,4) || (size-4)%ROW) return;
    for (const unsigned char *p=data+4;p<data+size;p+=ROW) {
        Conflict *c=&log->rows[log->count++];
        *c=(Conflict){.kind=p[0],.via=p[1],.first=number(p+12,8),.last=number(p+20,8),.times=(uint32_t)number(p+28,4)};
        memcpy(c->mac,p+2,6);
        memcpy(c->address,p+8,4);
        memcpy(c->port,p+32,FOREIGN_PORT);
        if (c->kind<FOREIGN_DHCP || c->kind>FOREIGN_ADDRESS || c->via>2 || c->first<=0 || c->last<c->first) { log->count=0; return; }
    }
}

static size_t rows(const ConflictLog *log,unsigned char *p)
{
    memset(p,0,CONFLICT_MAX*CONFLICT_ROW);
    for (size_t i=0;i<log->count;i++,p+=CONFLICT_ROW) {
        const Conflict *c=&log->rows[i];
        p[0]=c->kind;
        p[1]=c->via;
        memcpy(p+2,c->mac,6);
        memcpy(p+8,c->address,4);
        put(p+12,8,(uint64_t)c->first);
        put(p+20,8,(uint64_t)c->last);
        put(p+28,4,c->times);
        memcpy(p+32,c->port,FOREIGN_PORT);
    }
    return log->count*CONFLICT_ROW;
}

static bool keep(ConflictLog *log)
{
    unsigned char data[4+CONFLICT_MAX*CONFLICT_ROW];
    memcpy(data,mark,4);
    return private_write(LOG_NAME,LOG_NAME ".new",data,4+rows(log,data+4));
}

void conflicts_note(ConflictLog *log,const ForeignState *state,int64_t boot,int64_t wall)
{
    if (!log->loaded) load(log);
    bool now=false,later=false;
    for (size_t i=state->count;i--;) {
        const ForeignRow *r=&state->rows[i];
        int64_t at=wall-(boot-r->last);
        size_t k=0;
        while (k<log->count && (log->rows[k].kind!=r->kind || memcmp(log->rows[k].mac,r->mac,6))) k++;
        /* The two clocks drift by a second, so an old sighting is not a new one. */
        if (k<log->count && at<=log->rows[k].last+2) continue;
        Conflict c;
        if (k<log->count) {
            c=log->rows[k];
            if (at-c.last>AGAIN) { c.times++; now=true; } else later=true;
        } else {
            c=(Conflict){.first=at,.times=1,.kind=r->kind};
            memcpy(c.mac,r->mac,6);
            now=true;
            if (log->count<CONFLICT_MAX) log->count++;
            else k=CONFLICT_MAX-1; /* the oldest one makes room */
        }
        c.last=at;
        c.via=r->via;
        memcpy(c.address,r->address,4);
        memcpy(c.port,r->port,sizeof c.port);
        memmove(log->rows+1,log->rows,k*sizeof *log->rows); /* newest first */
        log->rows[0]=c;
    }
    if ((now || (later && wall-log->saved>=WRITE_EVERY)) && keep(log)) log->saved=wall;
}

size_t conflicts_request(ConflictLog *log,Admin *admin,const unsigned char *in,size_t n,unsigned char *out,int64_t now,bool room)
{
    out[0]=4;
    if (n!=67 || in[66]<1 || in[66]>2) return 1;
    if (!signed_in(admin,in,now)) { out[0]=2; return 1; }
    if (!log->loaded) load(log);
    if (in[66]==2) {
        log->count=0;
        if (!room || !keep(log)) { out[0]=STATUS_STORAGE; return 1; }
    }
    memset(out,0,CONFLICTS_REPLY);
    out[1]=(unsigned char)log->count;
    rows(log,out+2);
    return CONFLICTS_REPLY;
}
