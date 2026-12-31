#define BILLING_WRITER
#define main service_main
#include "policy/payment_worker.c"
#undef main
#include <assert.h>
static TextDraft draft;
static bool file_fails;
static unsigned char kept[4096];
static size_t kept_size;
/* The files of policy/payqr.c and policy/guard.c have tests of their own. */
bool private_write(const char *name,const char *other,const unsigned char *data,size_t size)
{
    (void)name; (void)other;
    if (file_fails) return false;
    memcpy(kept,data,size);
    kept_size=size;
    return true;
}
long private_read(const char *name,unsigned char *data,size_t size)
{
    (void)name;
    size_t n=kept_size<size ? kept_size : size;
    memcpy(data,kept,n);
    return kept_size ? (long)n : -1;
}

/* A whole text in parts, as the panel sends it. */
static int text(sqlite3 *db,Admin *admin,const unsigned char *data,size_t size,int today)
{
    unsigned char in[66+3+TEXT_PART]={1,TEXT_SAVE},out[16];
    memcpy(in+2,&admin->live,sizeof admin->live);
    for (size_t at=0;at<size;at+=TEXT_PART) {
        size_t part=size-at<TEXT_PART ? size-at : TEXT_PART;
        encode(in+66,2,at);
        in[68]=at+part==size;
        memcpy(in+69,data+at,part);
        size_t n=extra_request(&draft,admin,db,in,69+part,out,100,today,true);
        if (out[0]) return -out[0];
        assert(n==2);
    }
    return out[1];
}

static size_t card(unsigned char *p,int64_t id,int64_t seq,int link,const char *const words[4])
{
    unsigned char *start=p;
    *p++=1;
    encode(p,8,(uint64_t)id); encode(p+8,8,(uint64_t)seq); p[16]=(unsigned char)link;
    for (int i=0;i<3;i++) p[17+i]=(unsigned char)strlen(words[i]);
    encode(p+20,2,strlen(words[3]));
    p+=22;
    for (int i=0;i<4;i++) { memcpy(p,words[i],strlen(words[i])); p+=strlen(words[i]); }
    return (size_t)(p-start);
}

static size_t edit(unsigned char *p,int64_t id,int64_t rev,int64_t seq,int day,int method,const char *reference,const char *reason)
{
    *p=2;
    encode(p+1,8,(uint64_t)id); encode(p+9,8,(uint64_t)rev); encode(p+17,8,(uint64_t)seq); encode(p+25,4,(uint64_t)day);
    p[29]=(unsigned char)method; p[30]=(unsigned char)strlen(reference); p[31]=(unsigned char)strlen(reason);
    memcpy(p+32,reference,p[30]);
    memcpy(p+32+p[30],reason,p[31]);
    return 32u+p[30]+p[31];
}

static size_t ask(sqlite3 *db,Admin *admin,int op,const unsigned char *body,size_t size,unsigned char *out)
{
    unsigned char in[256]={1,(unsigned char)op};
    memcpy(in+2,&admin->live,sizeof admin->live);
    memcpy(in+66,body,size);
    return extra_request(&draft,admin,db,in,66+size,out,100,20261231,true);
}

static void beside(sqlite3 *db)
{
    enum { DAY=20261231 };
    unsigned char data[2048],body[37]={0};
    static unsigned char out[4200];
    Admin admin={.expires=5000,.limit=5000,.last=99};
    memset(&admin.live,7,sizeof admin.live);
    Entry e;
    const char *const words[]={"Tower A","উত্তর পাড়া","AP-2","দ্বিতীয় তলা\nকল করে যাবেন"};
    assert(text(db,&admin,data,card(data,1,0,2,words),DAY)==1);
    assert(text(db,&admin,data,card(data,1,0,2,words),DAY)==2); /* somebody else was first */
    assert(text(db,&admin,data,card(data,9,0,2,words),DAY)==-4 && text(db,&admin,data,card(data,1,1,5,words),DAY)==-4);
    const char *const bad[]={"a\nb","","",""};
    assert(text(db,&admin,data,card(data,1,1,1,bad),DAY)==-4);
    assert(ask(db,&admin,CARD_READ,body,8,out)==EXTRA_REPLY && !out[0] && out[1]==1 && !out[2] && number(out+3)==1 && number(out+11)==1 &&
        out[23]==2 && !memcmp(out+29,"Tower A",7));
    body[7]=1;
    assert(ask(db,&admin,CARD_READ,body,8,out)==EXTRA_REPLY && !out[1]);
    for (int i=1;i<=14;i++) assert(text(db,&admin,data,card(data,1,i,2,words),DAY)==1); /* the old ones are not kept for ever */
    sqlite3_stmt *q;
    assert(!sqlite3_prepare_v2(db,"SELECT count(*) FROM customer_card",-1,&q,NULL) && sqlite3_step(q)==SQLITE_ROW && sqlite3_column_int(q,0)==10);
    assert(!sqlite3_finalize(q));

    /* Other details of a payment. The money and the plan stay as they are. */
    assert(!store_apply(db,1,2,3,DAY,PAY,250,DAILY,&e) && e.account.revision==3);
    assert(text(db,&admin,data,edit(data,1,3,0,20261128,2,"TX9","Paid in November"),DAY)==1);
    assert(text(db,&admin,data,edit(data,1,3,0,20261128,2,"TX9","again"),DAY)==2);
    assert(text(db,&admin,data,edit(data,1,3,1,20270101,2,"","tomorrow"),DAY)==-4 && text(db,&admin,data,edit(data,1,2,0,DAY,2,"","no receipt"),DAY)==-4 &&
        text(db,&admin,data,edit(data,1,3,1,DAY,2,"TX9",""),DAY)==-4);
    PaymentNote note;
    assert(!note_read(db,1,3,&note) && note.method==2 && !strcmp(note.reference,"TX9"));
    unsigned char in[24]={0};
    encode(in,4,20261201); encode(in+4,4,DAY);
    memset(out,0,sizeof out);
    assert(!statement(db,in,out) && !number(out+1) && !number(out+25) && number(out+507)==250 && out[518]==1);
    encode(in,4,20261101); encode(in+4,4,20261130);
    memset(out,0,sizeof out);
    assert(!statement(db,in,out) && number(out+25)==250); /* bKash, in November */
    Entry now;
    assert(!store_latest(db,1,&now) && now.account.revision==3 && now.account.plan.end==e.account.plan.end);

    memset(body,0,sizeof body);
    encode(body,4,20260101); encode(body+4,4,DAY);
    assert(ask(db,&admin,BOOK,body,37,out)==BOOK_REPLY && out[1]==2 && !out[2]);
    const unsigned char *r=out+3;
    assert(number(r+8)==3 && decode32(r+16)==DAY && decode32(r+20)==20261128 && r[24]==PAY && !r[25] && r[26]==2 && number(r+28)==250 &&
        number(r+56)==1 && !decode32(r+64) && r[68]==3 && !memcmp(r+69,"TX9",3));
    r+=72;
    assert(number(r+8)==1 && r[25]==1 && !r[68]);
    body[16]=1;
    encode(body+17,4,DAY); encode(body+21,8,1); encode(body+29,8,3);
    assert(ask(db,&admin,BOOK,body,37,out)==BOOK_REPLY && out[1]==2 && number(out+11)==2 && number(out+3+69+8)==1); /* goes on after the third */
    memset(body+17,0,20);
    body[16]=2;
    assert(ask(db,&admin,BOOK,body,37,out)==BOOK_REPLY && !out[0]);
    body[16]=3;
    assert(ask(db,&admin,BOOK,body,37,out)==1 && out[0]==4);
    Admin nobody={0};
    assert(ask(db,&nobody,BOOK,body,37,out)==1 && out[0]==2);

    body[16]=1;
    assert(!sqlite3_exec(db,"UPDATE ledger SET grace=80010 WHERE rev=3",NULL,NULL,NULL));
    ask(db,&admin,BOOK,body,37,out);
    assert(decode32(out+3+64)==(unsigned)billing_shift((int)decode32(out+3+52),80010%PROMISE));

    /* A router that comes back after ten minutes counts once more. */
    ConflictLog log={0};
    ForeignState seen={.mode=FOREIGN_BLOCKED,.count=1,.rows={{.kind=FOREIGN_DHCP,.via=1,.mac={2,1},.address={10,1,1,1},.port="lan3",.last=1000}}};
    conflicts_note(&log,&seen,1000,900000);
    assert(log.count==1 && log.rows[0].times==1 && log.rows[0].first==900000 && kept_size==4+CONFLICT_ROW);
    kept_size=0;
    conflicts_note(&log,&seen,1030,900030);
    seen.rows[0].last=1200;
    conflicts_note(&log,&seen,1200,900200);
    assert(log.rows[0].times==1 && log.rows[0].last==900200 && !kept_size); /* not every time on the flash */
    seen.rows[0].last=2000;
    conflicts_note(&log,&seen,2000,901000);
    assert(log.rows[0].times==2 && kept_size);
    ConflictLog again={0};
    seen.count=0;
    conflicts_note(&again,&seen,5,902000);
    assert(again.count==1 && again.rows[0].times==2 && again.rows[0].last==901000 && !strcmp(again.rows[0].port,"lan3"));
    for (int i=0;i<CONFLICT_MAX+4;i++) {
        seen.count=1;
        seen.rows[0].mac[1]=(unsigned char)(i+10);
        seen.rows[0].last=6000+i;
        conflicts_note(&again,&seen,6000+i,908000+i);
    }
    assert(again.count==CONFLICT_MAX && again.rows[0].mac[1]==CONFLICT_MAX+13);
    unsigned char two[67]={1,CONFLICTS};
    memcpy(two+2,&admin.live,sizeof admin.live);
    two[66]=1;
    assert(conflicts_request(&again,&admin,two,67,out,100,true)==CONFLICTS_REPLY && out[1]==CONFLICT_MAX);
    two[66]=2;
    file_fails=true;
    assert(conflicts_request(&again,&admin,two,67,out,100,true)==1 && out[0]==7);
    file_fails=false;
    assert(conflicts_request(&again,&admin,two,67,out,100,true)==CONFLICTS_REPLY && !out[1] && kept_size==4);
    puts("PASS customer cards, corrected receipt details, the book of entries and the memory of other routers");
}
int main(int argc,char **argv) {
    assert(argc==2);
    sqlite3 *db=NULL;
    assert(!store_open(argv[1],true,&db));
    assert(!store_create(db,1,(Plan){20261230,30,6,250,0,0,0}));
    assert(!registry_upgrade(db) && !collection_index(db));
    assert(!store_schedule(db,0,0,20261231,2,30,5));
    Entry e;
    assert(!store_apply(db,1,0,1,20261231,PAY,250,DAILY,&e));
    assert(e.account.plan.end==20270130);
    unsigned char in[24]={0},out[1611]={0};
    encode(in,4,20261201);encode(in+4,4,20261231);
    assert(!statement(db,in,out));
    assert(number(out+1)==250);
    Journal j={.day=20261231,.kind=6,.amount=90,.memo="ISP"};
    assert(!store_journal(db,&j,false) && !store_journal(db,&j,true));
    assert(!statement(db,in,out));
    assert(number(out+113)==90 && out[121]==1 && out[123+28]==6 && number(out+123+29)==90);
    assert(!store_apply(db,1,1,2,20261231,UNDO,0,AUTO,&e));
    memset(out,0,sizeof out);
    assert(!statement(db,in,out) && number(out+1)==0);
    beside(db);
    assert(!sqlite3_close(db));
    puts("PASS report receipts, expiry, expense and reversal");
}
