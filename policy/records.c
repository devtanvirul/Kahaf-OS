#include "records.h"
#include "guard.h"
#include "../backend/impact.h"
#include <openssl/crypto.h>
#include <openssl/rand.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define NEWEST "(p.rev=(SELECT max(x.rev) FROM ledger x WHERE x.id=p.id) AND " \
    "EXISTS(SELECT 1 FROM customer c WHERE c.id=p.id AND c.retired=0))"
/* Same rule as the payment history. */
#define EFFECTIVE "SELECT coalesce(sum(p.amount),0) FROM ledger p LEFT JOIN ledger n " \
    "ON n.id=p.id AND n.rev=p.rev+1 WHERE p.op IN (1,2) AND NOT coalesce(n.op IN (2,3),0)"

void records_clear(RecordReview *review)
{
    OPENSSL_cleanse(review,sizeof *review);
}

static int run(sqlite3 *db,const char *sql)
{
    return sqlite3_exec(db,sql,NULL,NULL,NULL) ? DB_ERROR : OK;
}

/* One row of up to four integers. MISSING without a row. */
static int numbers(sqlite3 *db,const char *sql,const int64_t *in,int inputs,int64_t *out,int outputs)
{
    sqlite3_stmt *q=NULL;
    if (sqlite3_prepare_v2(db,sql,-1,&q,NULL)) return DB_ERROR;
    int rc=OK;
    for (int i=0;i<inputs;i++) if (sqlite3_bind_int64(q,i+1,in[i])) rc=DB_ERROR;
    int step=rc ? SQLITE_ERROR : sqlite3_step(q);
    if (step==SQLITE_ROW) for (int i=0;i<outputs;i++) out[i]=sqlite3_column_int64(q,i);
    else rc=step==SQLITE_DONE ? MISSING : DB_ERROR;
    return sqlite3_finalize(q) ? DB_ERROR : rc;
}

/* Exactly one changed row, or the caller rolls back. */
static int change(sqlite3 *db,const char *sql,int64_t a,int64_t b)
{
    sqlite3_stmt *q=NULL;
    if (sqlite3_prepare_v2(db,sql,-1,&q,NULL)) return DB_ERROR;
    bool ok=!sqlite3_bind_int64(q,1,a) && !sqlite3_bind_int64(q,2,b) && sqlite3_step(q)==SQLITE_DONE;
    if (sqlite3_finalize(q) || !ok) return DB_ERROR;
    return sqlite3_changes(db)==1 ? OK : STALE;
}

static int order(const void *a,const void *b)
{
    const ReceiptKey *x=a,*y=b;
    if (x->owner!=y->owner) return x->owner<y->owner ? -1 : 1;
    return x->revision<y->revision ? -1 : x->revision>y->revision;
}

static bool holds(const RecordReview *r,ReceiptKey key)
{
    for (int i=0;i<r->receipts.count;i++) if (!order(r->keys+i,&key)) return true;
    return false;
}

static int add(RecordReview *r,ReceiptKey key)
{
    if (r->receipts.count==RECORDS_LIMIT) return RANGE_ERROR;
    r->keys[r->receipts.count++]=key;
    return OK;
}

/* {operation, can still be corrected}. MISSING if it is not a receipt. */
static int inspect(sqlite3 *db,ReceiptKey key,int64_t out[2])
{
    return numbers(db,"SELECT p.op," NEWEST " FROM ledger p WHERE p.id=? AND p.rev=? AND p.op IN (1,2)",
        (int64_t[]){key.owner,key.revision},2,out,2);
}

static int gather(sqlite3 *db,RecordReview *r,const ReceiptKey *keys,int count)
{
    int64_t v[2];
    for (int i=0;i<count;i++) {
        if (keys[i].owner<=0 || keys[i].revision<=0) return BAD_INPUT;
        for (int k=0;k<i;k++) if (!order(keys+k,keys+i)) return BAD_INPUT;
        int rc=inspect(db,keys[i],v);
        if (rc) return rc==MISSING ? STALE : rc;
        if (v[1]) r->receipts.kept++;
        else if ((rc=add(r,keys[i]))) return rc;
    }
    int chosen=r->receipts.count;
    for (int i=0;i<chosen;i++) {
        ReceiptKey key=r->keys[i];
        int rc=inspect(db,key,v);
        while (!rc && v[0]==CORRECT) {
            key.revision--;
            rc=inspect(db,key,v);
            if (rc || holds(r,key)) break;
            rc=add(r,key);
            r->receipts.added++;
        }
        if (rc && rc!=MISSING) return rc;
    }
    return OK;
}

/* A replaced receipt is never dated after its correction, so a date range
 * cannot separate the two in the unsafe direction. */
static int range(sqlite3 *db,RecordReview *r,int64_t owner,int until)
{
    int64_t in[]={until,owner},v[2];
    int rc=numbers(db,"SELECT count(*),coalesce(sum(" NEWEST "),0) FROM ledger p WHERE p.op IN (1,2) "
        "AND p.day<=?1 AND (?2=0 OR p.id=?2)",in,2,v,2);
    if (rc) return rc;
    if (v[0]>INT32_MAX) return RANGE_ERROR;
    r->receipts.kept=(int)v[1];
    if (v[0]-v[1]>RECORDS_LIMIT) {
        r->receipts.count=(int)(v[0]-v[1]);
        return RANGE_ERROR;
    }
    sqlite3_stmt *q=NULL;
    if (sqlite3_prepare_v2(db,"SELECT p.id,p.rev FROM ledger p WHERE p.op IN (1,2) AND p.day<=?1 "
        "AND (?2=0 OR p.id=?2) AND NOT " NEWEST,-1,&q,NULL)) return DB_ERROR;
    int step=sqlite3_bind_int(q,1,until) || sqlite3_bind_int64(q,2,owner) ? SQLITE_ERROR : SQLITE_ROW;
    while (step==SQLITE_ROW && (step=sqlite3_step(q))==SQLITE_ROW)
        if (add(r,(ReceiptKey){sqlite3_column_int64(q,0),sqlite3_column_int64(q,1)})) step=SQLITE_ERROR;
    return sqlite3_finalize(q) || step!=SQLITE_DONE ? DB_ERROR : OK;
}

/* Read each row again. STALE if one is gone or became the newest entry. */
static int measure(sqlite3 *db,const RecordReview *r,int today,ReceiptImpact *out)
{
    ReceiptImpact v={.kept=r->receipts.kept,.added=r->receipts.added,.count=r->receipts.count};
    for (int i=0;i<v.count;i++) {
        int64_t in[]={r->keys[i].owner,r->keys[i].revision},f[4];
        int rc=numbers(db,"SELECT p.amount,p.day,coalesce((SELECT n.op IN (2,3) FROM ledger n "
            "WHERE n.id=p.id AND n.rev=p.rev+1),0)," NEWEST " FROM ledger p "
            "WHERE p.id=? AND p.rev=? AND p.op IN (1,2)",in,2,f,4);
        if (rc) return rc==MISSING ? STALE : rc;
        if (f[3]) return STALE;
        if (f[0]>INT64_MAX-v.taka) return RANGE_ERROR;
        if (f[2]) v.reversed++;
        else {
            v.taka+=f[0];
            if (f[1]>today/100*100) v.month+=f[0];
        }
        if (!i || f[1]<v.first) v.first=(int)f[1];
        if (f[1]>v.last) v.last=(int)f[1];
        v.customers+=!i || r->keys[i-1].owner!=r->keys[i].owner;
    }
    *out=v;
    return OK;
}

static int closing(sqlite3 *db,sqlite3_int64 owner,sqlite3_int64 version,int today,CloseImpact *out)
{
    Profile p;
    Entry e;
    int64_t v[2];
    int rc=registry_profile(db,owner,&p);
    if (!rc) rc=store_latest(db,owner,&e);
    if (rc) return rc;
    if (p.version!=version) return STALE;
    if (p.request==INT64_MAX || version==INT64_MAX) return RANGE_ERROR;
    if (today<e.account.last_day) return CLOCK_BACK;
    int64_t in[]={owner};
    rc=numbers(db,"SELECT count(*) FROM ledger WHERE id=?1 AND op IN (1,2)",in,1,v,1);
    if (!rc) rc=numbers(db,EFFECTIVE " AND p.id=?1",in,1,v+1,1);
    if (rc) return rc;
    *out=(CloseImpact){p.count,(int)v[0],e.account.plan.end,e.account.plan.credit,v[1],
                       e.account.revision,p.request};
    return OK;
}

/* Slot 1 counts only if it holds exactly the live rows and could be restored. */
static bool current(sqlite3 *db,const char *path)
{
    char slot[64];
    LedgerReview *r=NULL;
    LedgerImpact v;
    static const LedgerImpact none;
    if (!backup_path(1,slot) || backup_usable(db,1) || ledger_review_open(path,slot,&r)) return false;
    bool same=!ledger_review_read(r,&v);
    ledger_review_close(r);
    v.current_taka=v.candidate_taka=0;
    return same && !memcmp(&v,&none,sizeof v);
}

int records_saved(sqlite3 *db,const char *path)
{
    return current(db,path) || (!backup_create(db,path) && current(db,path)) ? OK : DB_ERROR;
}

static CopyState copies(sqlite3 *db,const char *path)
{
    CopyState s={0};
    backups_list(s.slots);
    s.plan=current(db,path) ? COPY_CURRENT : backups_full() ? COPY_REPLACE : COPY_ADD;
    return s;
}

static int start(RecordReview *r,Admin *admin,const Ticket *ticket,sqlite3 *db,int64_t now)
{
    if (!r || !db) return BAD_INPUT;
    if (!admin_authorized(admin,ticket,now)) return FORBIDDEN;
    records_clear(r);
    return now>INT64_MAX-60 ? RANGE_ERROR : OK;
}

static int issue(RecordReview *r,const Ticket *ticket,sqlite3 *db,const char *path,
                 int64_t now,int today,enum RecordKind kind)
{
    r->copy=copies(db,path);
    if (RAND_bytes(r->token,sizeof r->token)!=1) {
        records_clear(r);
        return AUTH_ERROR;
    }
    r->ticket=*ticket;
    r->deadline=now+60;
    r->day=today;
    r->kind=kind;
    return OK;
}

static int review(RecordReview *r,const Ticket *ticket,sqlite3 *db,const char *path,
                  int64_t now,int today,int rc)
{
    /* Report the size of an oversized or empty selection without approval. */
    if (rc==RANGE_ERROR && r->receipts.count>=RECORDS_LIMIT) {
        ReceiptImpact size={.count=r->receipts.count>RECORDS_LIMIT ? r->receipts.count : RECORDS_LIMIT+1,
                            .kept=r->receipts.kept};
        records_clear(r);
        r->receipts=size;
        return OK;
    }
    if (!rc && !r->receipts.count) return OK;
    qsort(r->keys,(size_t)r->receipts.count,sizeof *r->keys,order);
    if (!rc) rc=measure(db,r,today,&r->receipts);
    if (!rc) rc=issue(r,ticket,db,path,now,today,RECORD_RECEIPTS);
    if (rc) records_clear(r);
    return rc;
}

int records_pick(RecordReview *r,Admin *admin,const Ticket *ticket,sqlite3 *db,const char *path,
                 int64_t now,int today,const ReceiptKey *keys,int count)
{
    int rc=start(r,admin,ticket,db,now);
    if (rc) return rc;
    if (!keys || count<1 || count>RECORDS_PICK) return BAD_INPUT;
    return review(r,ticket,db,path,now,today,gather(db,r,keys,count));
}

int records_until(RecordReview *r,Admin *admin,const Ticket *ticket,sqlite3 *db,const char *path,
                  int64_t now,int today,sqlite3_int64 owner,int until)
{
    int rc=start(r,admin,ticket,db,now);
    if (rc) return rc;
    if (owner<0 || until<20000101 || until>today) return BAD_INPUT;
    return review(r,ticket,db,path,now,today,range(db,r,owner,until));
}

int records_close(RecordReview *r,Admin *admin,const Ticket *ticket,sqlite3 *db,const char *path,
                  int64_t now,int today,const AccountKey *owners,int count)
{
    int rc=start(r,admin,ticket,db,now);
    if (rc) return rc;
    if (!owners || count<1 || count>RECORDS_PICK) return BAD_INPUT;
    for (int i=0;i<count;i++) {
        if (owners[i].owner<=0 || owners[i].version<0) return BAD_INPUT;
        for (int k=0;k<i;k++) if (owners[k].owner==owners[i].owner) return BAD_INPUT;
    }
    memcpy(r->owners,owners,(size_t)count*sizeof *owners);
    r->accounts=count;
    CloseImpact *sum=&r->closing;
    for (int i=0;!rc && i<count;i++) {
        CloseImpact *v=r->parts+i;
        rc=closing(db,owners[i].owner,owners[i].version,today,v);
        if (rc) break;
        if (v->receipts>INT32_MAX-sum->receipts || v->devices>INT32_MAX-sum->devices ||
            v->credit>INT64_MAX-sum->credit || v->taka>INT64_MAX-sum->taka) rc=RANGE_ERROR;
        else {
            sum->devices+=v->devices;
            sum->receipts+=v->receipts;
            sum->credit+=v->credit;
            sum->taka+=v->taka;
            if (v->end>sum->end) sum->end=v->end;
        }
    }
    if (!rc) rc=issue(r,ticket,db,path,now,today,RECORD_CUSTOMER);
    if (rc) records_clear(r);
    return rc;
}

static bool same_receipts(const ReceiptImpact *a,const ReceiptImpact *b)
{
    return a->count==b->count && a->reversed==b->reversed && a->customers==b->customers &&
        a->first==b->first && a->last==b->last && a->taka==b->taka && a->month==b->month;
}

static int unchanged(sqlite3 *db,const RecordReview *r)
{
    if (r->kind==RECORD_RECEIPTS) {
        ReceiptImpact now;
        int rc=measure(db,r,r->day,&now);
        return rc ? rc : same_receipts(&now,&r->receipts) ? OK : STALE;
    }
    for (int i=0;i<r->accounts;i++) {
        CloseImpact now;
        const CloseImpact *old=r->parts+i;
        int rc=closing(db,r->owners[i].owner,r->owners[i].version,r->day,&now);
        if (rc) return rc;
        if (now.devices!=old->devices || now.receipts!=old->receipts || now.end!=old->end ||
            now.credit!=old->credit || now.taka!=old->taka || now.revision!=old->revision ||
            now.request!=old->request) return STALE;
    }
    return OK;
}

static int erase(sqlite3 *db,const RecordReview *r)
{
    int64_t before,after;
    /* Overwrite the freed bytes, so the old text does not stay in the file. */
    if (run(db,"PRAGMA secure_delete=ON;BEGIN IMMEDIATE")) return DB_ERROR;
    int rc=unchanged(db,r);
    if (!rc) rc=numbers(db,EFFECTIVE,NULL,0,&before,1);
    for (int i=0;!rc && i<r->receipts.count;i++) {
        int64_t in[]={r->keys[i].owner,r->keys[i].revision},none;
        rc=change(db,"UPDATE ledger SET op=4,basis=1,base=rev-1,amount=0,months=0 "
            "WHERE id=? AND rev=? AND op IN (1,2)",in[0],in[1]);
        if (!rc && (rc=numbers(db,"DELETE FROM payment_note WHERE id=? AND rev=?",in,2,&none,0))==MISSING)
            rc=OK;
        if (!rc && (rc=numbers(db,"DELETE FROM receipt_edit WHERE id=? AND rev=?",in,2,&none,0))==MISSING) rc=OK;
        if (!rc && (!i || r->keys[i-1].owner!=in[0])) {
            rc=change(db,"INSERT INTO audit SELECT id,version+1,request+1,?2,7,NULL,NULL,NULL "
                "FROM customer WHERE id=?1 AND day<=?2",in[0],r->day);
            if (!rc) rc=change(db,"UPDATE customer SET version=version+1,request=request+1,day=?2 "
                "WHERE id=?1",in[0],r->day);
        }
    }
    /* The collected total must fall by exactly the reviewed amount. */
    if (!rc) rc=numbers(db,EFFECTIVE,NULL,0,&after,1);
    if (!rc && before-after!=r->receipts.taka) rc=DB_ERROR;
    if (!rc) rc=run(db,"COMMIT");
    if (rc && !sqlite3_get_autocommit(db)) run(db,"ROLLBACK");
    return rc;
}

static int apply(sqlite3 *db,const RecordReview *r,const char *path)
{
    if (records_saved(db,path)) return EXISTS;
    int rc;
    if (r->kind==RECORD_RECEIPTS) rc=erase(db,r);
    else {
        ChangeSet list[RECORDS_PICK]={0};
        for (int i=0;i<r->accounts;i++)
            list[i]=(ChangeSet){.change=RETIRE,.customer=r->owners[i].owner,.expected=r->owners[i].version,
                                .request=r->parts[i].request+1,.day=r->day};
        rc=run(db,"PRAGMA secure_delete=ON");
        if (!rc) rc=registry_retire(db,list,r->accounts);
    }
    /* Report a clean failure only after reading the untouched records back. */
    if (rc==DB_ERROR && sqlite3_get_autocommit(db) && !unchanged(db,r)) rc=EXISTS;
    return rc;
}

int records_confirm(RecordReview *review,Admin *admin,const Ticket *ticket,sqlite3 *db,
                    const char *path,int64_t now,int today,const unsigned char token[16],
                    enum RecordKind *kind,int *count)
{
    if (!review || !db || !path || !token || !kind || !count) return BAD_INPUT;
    if (!admin_authorized(admin,ticket,now)) return FORBIDDEN;
    if (!review->kind || CRYPTO_memcmp(token,review->token,16) ||
        CRYPTO_memcmp(&review->ticket,ticket,sizeof *ticket)) return STALE;
    /* Holds off the customer portal, so the backup and the deletion see the
     * same records. */
    int guard=now<review->deadline && today==review->day ? store_guard(3000) : -1;
    int rc=guard<0 ? STALE : unchanged(db,review);
    if (!rc) {
        CopyState copy=copies(db,path);
        if (copy.plan!=review->copy.plan || memcmp(copy.slots,review->copy.slots,sizeof copy.slots))
            rc=STALE;
    }
    if (!rc) rc=apply(db,review,path);
    if (!rc) {
        *kind=review->kind;
        *count=review->kind==RECORD_RECEIPTS ? review->receipts.count : review->accounts;
    }
    if (guard>=0) close(guard);
    records_clear(review);
    return rc;
}
