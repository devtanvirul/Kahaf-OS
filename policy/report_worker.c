#define _POSIX_C_SOURCE 200809L
#include "report_service.h"
#include "usage_store.h"
#ifdef PAIR_REVIEW_LAB
#include "pair.h"
#include <openssl/rand.h>
#endif
#include <errno.h>
#include <string.h>
#include "../native/credentials.h"
#include <openssl/crypto.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

static bool open_store(const char *name,sqlite3 **out,bool upgrade)
{
    struct stat st;
    if (lstat(name,&st) || !S_ISREG(st.st_mode) || st.st_uid!=geteuid() ||
        st.st_nlink!=1 || (st.st_mode&0077)) return false;
    int flags=upgrade ? SQLITE_OPEN_READWRITE : SQLITE_OPEN_READONLY;
    return !sqlite3_open_v2(name,out,flags|SQLITE_OPEN_NOFOLLOW,NULL) &&
        sqlite3_db_readonly(*out,"main")==!upgrade &&
        !sqlite3_exec(*out,"PRAGMA trusted_schema=OFF",NULL,NULL,NULL) &&
        (upgrade || !sqlite3_exec(*out,"PRAGMA query_only=ON",NULL,NULL,NULL));
}

static bool valid_billing(ReportService *s)
{
    sqlite3_stmt *q=NULL;
    const char *sql="SELECT application_id,user_version FROM pragma_application_id,"
        "pragma_user_version WHERE (SELECT count(*) FROM sqlite_schema WHERE type='table' "
        "AND name IN ('customer','device','ledger','audit'))=4";
    bool ok=!sqlite3_prepare_v2(s->billing,sql,-1,&q,NULL) && sqlite3_step(q)==SQLITE_ROW &&
        sqlite3_column_int64(q,0)==1262572358 && sqlite3_column_int(q,1)==2;
    sqlite3_finalize(q);
    return ok;
}

typedef struct {
    ReportService service;
    struct stat ledger,billing;
#ifdef PAIR_REVIEW_LAB
    PairReview *pair;
    struct stat stamp[2];
    unsigned char selection[113],impact[76];
    size_t length;
    unsigned char handle[16];
    int64_t opened;
#endif
} Reader;

static bool same_store(const char *path,const struct stat *saved)
{
    struct stat st;
    return !lstat(path,&st) && S_ISREG(st.st_mode) && st.st_dev==saved->st_dev &&
        st.st_ino==saved->st_ino && st.st_uid==geteuid() && st.st_nlink==1 &&
        !(st.st_mode&0077);
}

#ifdef PAIR_REVIEW_LAB
static void close_pair(Reader *r)
{
    pair_close(r->pair);
    r->pair=NULL;
    r->length=0;
    OPENSSL_cleanse(r->selection,sizeof r->selection);
    OPENSSL_cleanse(r->impact,sizeof r->impact);
    OPENSSL_cleanse(r->handle,sizeof r->handle);
}

static void put_number(unsigned char *out,int size,uint64_t value)
{
    while (size) { out[--size]=(unsigned char)value; value>>=8; }
}

/* Compare both sides of the read, including mode changes restored before recheck. */
static bool unchanged(Reader *r,bool capture)
{
    const char *names[]={"usage.db","billing.db"};
    for (int i=0;i<2;i++) {
        struct stat st,*saved=&r->stamp[i];
        if (lstat(names[i],&st) || !same_store(names[i],i ? &r->billing : &r->ledger))
            return false;
        if (capture) *saved=st;
        if (st.st_dev!=saved->st_dev || st.st_ino!=saved->st_ino ||
            st.st_size!=saved->st_size || st.st_ctim.tv_sec!=saved->st_ctim.tv_sec ||
            st.st_ctim.tv_nsec!=saved->st_ctim.tv_nsec) return false;
    }
    return true;
}

static bool traffic(Reader *r,int64_t wall,unsigned char *out)
{
    TrafficSelection rows[7];
    const unsigned char *data=r->selection;
    size_t count=(r->length-1)/16;
    if ((r->length-1)%16 || (count ? data[0]!=SELECT_DEVICES : data[0]!=ALL_TRAFFIC))
        return false;
    for (size_t i=0;i<count;i++) {
        uint64_t ids[2]={0};
        for (int k=0;k<16;k++) ids[k/8]=ids[k/8]*256+data[1+i*16+k];
        if (ids[0]>INT64_MAX || ids[1]>INT64_MAX) return false;
        rows[i]=(TrafficSelection){ids[0],ids[1]};
    }
    TrafficImpact v;
    if (history_preview(r->service.ledger,r->service.billing,wall,data[0],
                        count ? rows : NULL,count,&v) || !unchanged(r,false)) return false;
    put_number(out,4,v.as_of_day);
    put_number(out+4,4,v.affected.first);
    put_number(out+8,4,v.affected.last);
    uint64_t values[]={v.affected.device_rows,v.affected.days_by_customer,
        v.removed_days,v.adjusted_days,v.affected.up,v.affected.down,
        v.remaining_up,v.remaining_down};
    for (int i=0;i<8;i++) put_number(out+12+i*8,8,values[i]);
    return true;
}

static size_t pair_request(Reader *r,const unsigned char *in,size_t n,unsigned char *out,
                           int64_t now,int64_t wall)
{
    out[0]=4;
    if (in[1]==33 ? (n<67 || n>66+sizeof r->selection) :
        in[1]==30 ? (n!=67 || in[66]!=1) : n!=82) return 1;
    Ticket t;
    memcpy(&t,in+2,sizeof t);
    bool authorized=admin_authorized(&r->service.admin,&t,now);
    OPENSSL_cleanse(&t,sizeof t);
    if (!authorized) { out[0]=2; return 1; }
    if (in[1]==33) {
        close_pair(r);
        r->length=n-66;
        memcpy(r->selection,in+66,r->length);
        if (!unchanged(r,true) || !traffic(r,wall,r->impact) ||
            RAND_bytes(r->handle,sizeof r->handle)!=1) {
            close_pair(r);
            return 1;
        }
        r->opened=now;
        out[0]=0;
        memcpy(out+1,r->handle,16);
        memcpy(out+17,r->impact,sizeof r->impact);
        return 17+sizeof r->impact;
    }
    if (in[1]>=34) {
        if (!r->length || CRYPTO_memcmp(in+66,r->handle,16)) return 1;
        unsigned char actual[76];
        bool ok=in[1]==35 || (unchanged(r,false) && traffic(r,wall,actual) &&
                              !memcmp(actual,r->impact,sizeof actual));
        close_pair(r);
        if (!ok) return 1;
        out[0]=0;
        out[1]=1;
        return 2;
    }
    if (in[1]!=30) {
        if (!r->pair || CRYPTO_memcmp(in+66,r->handle,16)) return 1;
        int rc=in[1]==31 ? pair_recheck(r->pair,wall) : OK;
        close_pair(r);
        if (rc) return 1;
        out[0]=0;
        out[1]=1;
        return 2;
    }
    close_pair(r);
    PairImpact v;
    if (!r->service.ledger || pair_review("paired-copy",wall,&r->pair,&v) ||
        RAND_bytes(r->handle,sizeof r->handle)!=1) {
        close_pair(r);
        return 1;
    }
    r->opened=now;
    out[0]=0;
    memcpy(out+1,r->handle,16);
    int dates[]={v.as_of_day,v.current.first,v.current.last,v.saved.first,v.saved.last};
    for (int i=0;i<5;i++) put_number(out+17+4*i,4,dates[i]);
    uint64_t values[]={v.current.up,v.current.down,v.saved.up,v.saved.down,
        v.accounts.added,v.accounts.removed,v.accounts.changed,
        v.devices.added,v.devices.removed,v.devices.changed,
        v.billing.current_taka,v.billing.candidate_taka,
        v.billing.customers.added,v.billing.customers.removed,v.billing.customers.changed,
        v.billing.devices.added,v.billing.devices.removed,v.billing.devices.changed,
        v.current.days_by_customer,v.saved.days_by_customer};
    for (int i=0;i<20;i++) put_number(out+37+8*i,8,values[i]);
    return 197;
}
#endif

static size_t dispatch(void *ctx,unsigned char *in,size_t n,unsigned char *out)
{
    struct timespec elapsed,wall;
    if (clock_gettime(CLOCK_MONOTONIC,&elapsed) || clock_gettime(CLOCK_REALTIME,&wall)) {
        out[0]=5;
        return 1;
    }
    Reader *reader=ctx;
    ReportService *s=&reader->service;
    /* Every authenticated read depends on the directory. Never resume an
     * old session after losing the identity or privacy of the billing file. */
    if (!s->billing || !same_store("billing.db",&reader->billing)) {
        OPENSSL_cleanse(&s->admin,sizeof s->admin);
        OPENSSL_cleanse(&s->walk,sizeof s->walk);
        if (s->billing) sqlite3_close(s->billing);
        s->billing=NULL;
        out[0]=5;
        return 1;
    }
    if (s->ledger && n>=2 && (in[1]==5 || in[1]==6)) {
        if (!same_store("usage.db",&reader->ledger)) {
            /* Do not follow a replacement or continue serving an unlinked file.
             * A clean restart must validate the new store before resuming. */
            OPENSSL_cleanse(&s->walk,sizeof s->walk);
            sqlite3_close(s->ledger);
            s->ledger=NULL;
        }
    }
#ifdef PAIR_REVIEW_LAB
    if ((reader->pair || reader->length) && (!s->ledger || elapsed.tv_sec<reader->opened ||
        elapsed.tv_sec-reader->opened>=120 || elapsed.tv_sec>=s->admin.expires))
        close_pair(reader);
    if (n>=2 && in[0]==1 && in[1]>=30 && in[1]<=35) {
        if (!s->ledger || !same_store("usage.db",&reader->ledger)) {
            close_pair(reader);
            out[0]=5;
            return 1;
        }
        return pair_request(reader,in,n,out,elapsed.tv_sec,wall.tv_sec);
    }
    size_t bytes=report_request(s,in,n,out,elapsed.tv_sec,wall.tv_sec);
    if (n>=2 && !out[0] && (in[1]==1 || in[1]==2)) close_pair(reader);
    return bytes;
#else
    return report_request(s,in,n,out,elapsed.tv_sec,wall.tv_sec);
#endif
}

/* Isolated lab executable. No network endpoint or production startup hook. */
int main(int argc,char **argv)
{
    if (argc!=3 || !geteuid() || !getegid()) return 1;
    bool upgrade=!strcmp(argv[1],"--upgrade-usage");
    const char *state=argv[upgrade ? 2 : 1];
    if (state[0]!='/' || (!upgrade && argv[2][0]!='/')) return 1;
    umask(0077);
    int dir=state_lock(state);
    if (dir<0) return 1;
    Reader reader={0};
    ReportService *s=&reader.service;
    bool ok=load_verifier(&s->verifier) && !lstat("billing.db",&reader.billing) &&
        open_store("billing.db",&s->billing,false) && same_store("billing.db",&reader.billing) &&
        valid_billing(s);
    if (ok && !upgrade && lstat("usage.db",&reader.ledger) && errno==ENOENT) {
        /* No ledger. Keep authenticated directory reads available. */
        ok=service_loop(argv[2],dispatch,&reader);
    } else if (ok) {
        ok=open_store("usage.db",&s->ledger,upgrade);
        if (ok) ok=upgrade ? usage_upgrade(s->ledger) :
            usage_current(s->ledger) && service_loop(argv[2],dispatch,&reader);
    }
#ifdef PAIR_REVIEW_LAB
    close_pair(&reader);
#endif
    if (s->billing) sqlite3_close(s->billing);
    if (s->ledger) sqlite3_close(s->ledger);
    OPENSSL_cleanse(&reader,sizeof reader);
    close(dir);
    return ok ? 0 : 1;
}
