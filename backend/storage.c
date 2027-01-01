#include "storage_internal.h"
#include <string.h>

#define LEDGER(max_op) \
    "CREATE TABLE ledger(" \
    "id INTEGER CHECK(id>0), rev INTEGER CHECK(rev>=0)," \
    "request INTEGER NOT NULL CHECK(request>=rev), day INTEGER NOT NULL," \
    "op INTEGER NOT NULL CHECK(op BETWEEN 0 AND " max_op ")," \
    "basis INTEGER NOT NULL CHECK(basis IN (0,1))," \
    "base INTEGER NOT NULL CHECK(base>=0)," \
    "amount INTEGER NOT NULL CHECK(amount>=0)," \
    "months INTEGER NOT NULL CHECK(months BETWEEN 0 AND 120)," \
    "until_day INTEGER NOT NULL CHECK(until_day BETWEEN 10000101 AND 99991231)," \
    "anchor INTEGER NOT NULL CHECK(anchor BETWEEN 1 AND 31)," \
    "grace INTEGER NOT NULL CHECK(grace BETWEEN -1 AND 2147483647)," \
    "fee INTEGER NOT NULL CHECK(fee>=0), credit INTEGER NOT NULL CHECK(credit>=0)," \
    "blocked INTEGER NOT NULL CHECK(blocked IN (0,1))," \
    "forced INTEGER NOT NULL CHECK(forced IN (0,1))," \
    "CHECK((rev=0 AND request=0 AND day=0 AND op=0 AND base=0) OR" \
    " (rev>0 AND day BETWEEN 10000101 AND 99991231 AND op>0 AND base<rev))," \
    "PRIMARY KEY(id,rev), UNIQUE(id,request)," \
    "FOREIGN KEY(id,base) REFERENCES ledger(id,rev)) STRICT, WITHOUT ROWID;"
static const char schema[] = LEDGER("3")
    "PRAGMA application_id=1262572358; PRAGMA user_version=1;";

static int run(sqlite3 *db, const char *sql)
{
    return sqlite3_exec(db,sql,NULL,NULL,NULL)==SQLITE_OK ? OK : DB_ERROR;
}

static bool single(sqlite3 *db, const char *sql, const char *wanted)
{
    sqlite3_stmt *s = NULL;
    if (sqlite3_prepare_v2(db,sql,-1,&s,NULL)!=SQLITE_OK) return false;
    const unsigned char *v = sqlite3_step(s)==SQLITE_ROW ? sqlite3_column_text(s,0) : NULL;
    bool match = v && !strcmp((const char *)v,wanted) && sqlite3_step(s)==SQLITE_DONE;
    return sqlite3_finalize(s)==SQLITE_OK && match;
}

static int finish(sqlite3 *db, int rc)
{
    if (rc==OK) rc=run(db,"COMMIT");
    if (rc!=OK) run(db,"ROLLBACK");
    return rc;
}

int storage_expand_ledger(sqlite3 *db)
{
    return run(db,"ALTER TABLE ledger RENAME TO previous_ledger;"
               LEDGER("4")
               "INSERT INTO ledger SELECT * FROM previous_ledger;"
               "DROP TABLE previous_ledger;");
}

int store_open(const char *path, bool initialize, sqlite3 **out)
{
    if (!out) return BAD_INPUT;
    *out=NULL;
    if (!path || !*path || !strcmp(path,":memory:") || !strncmp(path,"file:",5))
        return BAD_INPUT;
    sqlite3 *db=NULL;
    int flags=SQLITE_OPEN_NOFOLLOW | SQLITE_OPEN_READWRITE | (initialize ? SQLITE_OPEN_CREATE : 0);
    if (sqlite3_open_v2(path,&db,flags,NULL)!=SQLITE_OK ||
        sqlite3_busy_timeout(db,2000)!=SQLITE_OK ||
        run(db,"PRAGMA trusted_schema=OFF; PRAGMA foreign_keys=ON; PRAGMA synchronous=EXTRA; BEGIN IMMEDIATE"))
        goto fail;
    if (initialize) {
        if (!single(db,"PRAGMA application_id","0") ||
            !single(db,"PRAGMA user_version","0") ||
            !single(db,"SELECT count(*) FROM sqlite_schema","0") || run(db,schema))
            goto fail;
    }
    if (!single(db,"PRAGMA application_id","1262572358") ||
        (!single(db,"PRAGMA user_version","1") &&
         !(single(db,"PRAGMA user_version","2") &&
           single(db,"SELECT count(*) FROM customer,device,audit WHERE 0","0"))) ||
        !single(db,"PRAGMA foreign_keys","1") ||
        !single(db,"PRAGMA synchronous","3") ||
        !single(db,"PRAGMA quick_check","ok") ||
        !single(db,"SELECT count(*) FROM pragma_foreign_key_check","0") ||
        !single(db,"SELECT count(*) FROM ledger WHERE 0","0") ||
        run(db,"COMMIT") || !single(db,"PRAGMA journal_mode=DELETE","delete"))
        goto fail;
    *out=db;
    return OK;
fail:
    sqlite3_close(db);
    return DB_ERROR;
}

static bool valid_id(uint64_t id) { return id && id<=INT64_MAX; }

/* The day the internet was switched off by hand, the first of the current run. */
static int read_cut(sqlite3 *db, Account *a)
{
    const char *sql="SELECT day FROM ledger WHERE id=?1 AND rev<=?2 AND blocked+forced>0 AND rev>"
        "coalesce((SELECT max(rev) FROM ledger WHERE id=?1 AND rev<=?2 AND blocked+forced=0),-1) "
        "ORDER BY rev LIMIT 1";
    sqlite3_stmt *s=NULL;
    if (sqlite3_prepare_v2(db,sql,-1,&s,NULL)!=SQLITE_OK) return DB_ERROR;
    int rc=DB_ERROR;
    if (!sqlite3_bind_int64(s,1,(sqlite3_int64)a->id) &&
        !sqlite3_bind_int64(s,2,(sqlite3_int64)a->revision) && sqlite3_step(s)==SQLITE_ROW) {
        a->cut=sqlite3_column_int(s,0);
        rc=OK;
    }
    return sqlite3_finalize(s)==SQLITE_OK ? rc : DB_ERROR;
}

static int read_entry(sqlite3 *db, uint64_t id, int64_t ceiling, Entry *out)
{
    const char *sql="SELECT rev,request,day,op,basis,base,amount,months,"
        "until_day,anchor,grace,fee,credit,blocked,forced FROM ledger "
        "WHERE id=? AND rev<=? ORDER BY rev DESC LIMIT 1";
    sqlite3_stmt *s=NULL;
    if (sqlite3_prepare_v2(db,sql,-1,&s,NULL)!=SQLITE_OK) return DB_ERROR;
    int rc=DB_ERROR;
    if (!sqlite3_bind_int64(s,1,id) && !sqlite3_bind_int64(s,2,ceiling)) {
        int step=sqlite3_step(s);
        if (step==SQLITE_DONE) rc=MISSING;
        if (step==SQLITE_ROW) {
            int64_t v[15];
            for (int i=0;i<15;i++) v[i]=sqlite3_column_int64(s,i);
            Plan p={v[8],v[9],v[10],v[11],v[12],v[13],v[14]};
            Account a={.plan=p,.id=id,.revision=v[0],.last_request=v[1],.last_day=v[2]};
            if (billing_state(&p,a.revision ? a.last_day : p.end)!=INVALID) {
                *out=(Entry){a,v[3],v[4],v[5],v[6],v[7]};
                rc=OK;
            }
        }
    }
    if (sqlite3_finalize(s)!=SQLITE_OK) return DB_ERROR;
    if (!rc && (out->account.plan.blocked || out->account.plan.forced)) rc=read_cut(db,&out->account);
    return rc;
}

int store_before(sqlite3 *db, uint64_t id, uint64_t before, Entry *out)
{
    if (!before) return store_latest(db,id,out);
    if (!db || !valid_id(id) || !valid_id(before) || !out) return BAD_INPUT;
    Entry e;
    int rc=read_entry(db,id,(int64_t)before-1,&e);
    if (rc) return rc;
    if (e.account.revision!=before-1) return MISSING;
    *out=e;
    return OK;
}

int store_tariff(sqlite3 *db,int64_t owner,Tariff *out)
{
    if (!db || !out || owner<0) return BAD_INPUT;
    *out=(Tariff){.mode=owner ? 0 : 1,.global=1};
    /* A pre-upgrade database does not need a write just to read a bill. */
    if (sqlite3_table_column_metadata(db,"main","tariff",NULL,NULL,NULL,NULL,NULL,NULL)!=SQLITE_OK)
        return single(db,"SELECT count(*) FROM sqlite_schema WHERE name='tariff'","0") ? OK : DB_ERROR;
    sqlite3_stmt *s=NULL;
    const char *sql="SELECT coalesce(max(seq),0),"
        "coalesce((SELECT mode FROM tariff WHERE owner=?1 ORDER BY seq DESC LIMIT 1),0),"
        "coalesce((SELECT mode FROM tariff WHERE owner=0 ORDER BY seq DESC LIMIT 1),1),"
        "coalesce((SELECT bill_day FROM tariff WHERE owner=?1 ORDER BY seq DESC LIMIT 1),0),"
        "coalesce((SELECT grace_day FROM tariff WHERE owner=?1 ORDER BY seq DESC LIMIT 1),0),"
        "coalesce((SELECT bill_day FROM tariff WHERE owner=0 ORDER BY seq DESC LIMIT 1),0),"
        "coalesce((SELECT grace_day FROM tariff WHERE owner=0 ORDER BY seq DESC LIMIT 1),0) FROM tariff";
    if (sqlite3_prepare_v2(db,sql,-1,&s,NULL)) return DB_ERROR;
    int rc=DB_ERROR;
    if (!sqlite3_bind_int64(s,1,owner) && sqlite3_step(s)==SQLITE_ROW) {
        *out=(Tariff){sqlite3_column_int64(s,0),sqlite3_column_int(s,1),sqlite3_column_int(s,2),
            sqlite3_column_int(s,3),sqlite3_column_int(s,4),sqlite3_column_int(s,5),sqlite3_column_int(s,6)};
        if (!owner) out->mode=out->global;
        if (out->global>=1 && out->global<=2 && out->mode>=0 && out->mode<=2) rc=OK;
    }
    return sqlite3_finalize(s) ? DB_ERROR : rc;
}

int store_tariff_save(sqlite3 *db,int64_t owner,int64_t seq,int day,int mode)
{
    return store_schedule(db,owner,seq,day,mode,0,0);
}

static int append_schedule(sqlite3 *db,int64_t owner,int64_t seq,int day,int mode,int bill_day,int grace_day)
{
    if (bill_day<0 || bill_day>31 || grace_day<0 || grace_day>31 || (mode!=2 && (bill_day || grace_day))) return BAD_INPUT;
    if (!db || owner<0 || seq<0 || mode<(!owner) || mode>2 || day<20000101 || day>21991231) return BAD_INPUT;
    Tariff t;
    int rc=store_tariff(db,owner,&t);
    if (rc || t.seq!=seq || (t.mode==mode && t.bill_day==bill_day && t.grace_day==grace_day)) return rc ? rc : STALE;
    if (!seq && run(db,TARIFF_SCHEMA)) return DB_ERROR;
    sqlite3_stmt *s=NULL;
    const char *sql="INSERT INTO tariff(owner,day,mode,bill_day,grace_day) SELECT ?1,?2,?3,?4,?5 WHERE ?1=0 OR EXISTS("
        "SELECT 1 FROM customer WHERE id=?1 AND retired=0)";
    if (sqlite3_prepare_v2(db,sql,-1,&s,NULL)) return DB_ERROR;
    if (sqlite3_bind_int64(s,1,owner) || sqlite3_bind_int(s,2,day) || sqlite3_bind_int(s,3,mode) ||
        sqlite3_bind_int(s,4,bill_day) || sqlite3_bind_int(s,5,grace_day) ||
        sqlite3_step(s)!=SQLITE_DONE) rc=DB_ERROR;
    else if (!sqlite3_changes(db)) rc=MISSING;
    if (sqlite3_finalize(s)) rc=DB_ERROR;
    return rc;
}

int store_schedule(sqlite3 *db,int64_t owner,int64_t seq,int day,int mode,int bill_day,int grace_day)
{
    if (!db || run(db,"BEGIN IMMEDIATE")) return DB_ERROR;
    return finish(db,append_schedule(db,owner,seq,day,mode,bill_day,grace_day));
}

int store_latest(sqlite3 *db, uint64_t id, Entry *out)
{
    if (!db || !valid_id(id) || !out) return BAD_INPUT;
    int rc=read_entry(db,id,INT64_MAX,out);
    if (rc) return rc;
    Tariff t;
    rc=store_tariff(db,id,&t);
    if (!rc) {
        out->account.monthly_only=(t.mode ? t.mode : t.global)==2;
        out->account.bill_day=t.mode ? t.bill_day : t.default_bill;
        out->account.grace_day=t.mode ? t.grace_day : t.default_grace;
    }
    return rc;
}

/* One row is both the immutable event and its resulting account snapshot. */
static int append(sqlite3 *db, Entry e)
{
    Account a=e.account;
    Plan p=a.plan;
    int64_t v[]={a.id,a.revision,a.last_request,a.last_day,e.op,e.basis==PAID_END,
        e.base_revision,e.amount,e.months,p.end,p.anchor,p.grace,p.fee,
        p.credit,p.blocked,p.forced};
    sqlite3_stmt *s=NULL;
    const char *sql="INSERT INTO ledger VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?)";
    if (sqlite3_prepare_v2(db,sql,-1,&s,NULL)!=SQLITE_OK) return DB_ERROR;
    int rc=OK;
    for (int i=0;i<16;i++)
        if (sqlite3_bind_int64(s,i+1,v[i])) rc=DB_ERROR;
    if (!rc && sqlite3_step(s)!=SQLITE_DONE) rc=DB_ERROR;
    return sqlite3_finalize(s)==SQLITE_OK ? rc : DB_ERROR;
}

int storage_initial(sqlite3 *db, uint64_t id, Plan plan)
{
    if (!db || !valid_id(id) || billing_state(&plan,plan.end)==INVALID) return BAD_INPUT;
    Entry old;
    int rc=store_latest(db,id,&old);
    if (rc==OK) rc=EXISTS;
    else if (rc==MISSING) rc=append(db,(Entry){.account={.plan=plan,.id=id}});
    return rc;
}

int store_create(sqlite3 *db, uint64_t id, Plan plan)
{
    if (!db) return BAD_INPUT;
    if (run(db,"BEGIN IMMEDIATE")) return DB_ERROR;
    if (!single(db,"PRAGMA user_version","1")) return finish(db,BAD_INPUT);
    return finish(db,storage_initial(db,id,plan));
}

int store_policy(sqlite3 *db, uint64_t id, uint64_t expected, uint64_t request,
                 int day, bool blocked, bool forced)
{
    if (!db || !valid_id(id) || !valid_id(request)) return BAD_INPUT;
    if (run(db,"BEGIN IMMEDIATE")) return DB_ERROR;
    if (!single(db,"PRAGMA user_version","2")) return finish(db,BAD_INPUT);
    Entry prev;
    int rc=store_latest(db,id,&prev);
    if (rc) return finish(db,rc);
    Account a=prev.account;
    if (request<=a.last_request) return finish(db,REPLAY);
    if (expected!=a.revision) return finish(db,STALE);
    if (billing_state(&a.plan,day)==INVALID) return finish(db,BAD_INPUT);
    if (day<a.last_day) return finish(db,CLOCK_BACK);
    a.plan.blocked=blocked;
    a.plan.forced=forced;
    a.last_request=request;
    a.last_day=day;
    ++a.revision;
    return finish(db,append(db,(Entry){a,POLICY,AUTO,expected,0,0}));
}

/* Caller owns the transaction. Preview and append use identical rules. A cut is
 * the last day that counts for the bill, or 0. */
static int propose(sqlite3 *db, uint64_t id, uint64_t expected, uint64_t request,
                   int day, int cut, enum Operation op, int64_t amount, enum Basis basis, Entry *out)
{
    if (!db || !out || !valid_id(id) || !valid_id(request) ||
        (op!=PAY && op!=CORRECT && op!=UNDO) ||
        (op==UNDO && (amount || basis!=AUTO))) return BAD_INPUT;
    Entry prev;
    int rc=store_latest(db,id,&prev);
    if (rc) return rc;
    Account a=prev.account;
    if (request<=a.last_request) return REPLAY;
    if (expected!=a.revision) return STALE;
    Receipt receipt={0};
    uint64_t base=expected;
    if (op==PAY) {
        if (cut && (!a.cut || cut<a.cut)) a.cut=cut;
        rc=billing_pay(&a,request,day,amount,basis,&receipt);
    } else {
        if (prev.op!=PAY && prev.op!=CORRECT) return STALE;
        base=prev.base_revision;
        Entry original;
        if (read_entry(db,id,base,&original) || original.account.revision!=base)
            return DB_ERROR;
        Receipt old={original.account,a,prev.amount,prev.months};
        if (op==UNDO) rc=billing_undo(&a,request,day,&old);
        else rc=billing_correct(&a,request,day,&old,amount,basis,&receipt);
    }
    if (!rc) *out=(Entry){a,op,basis,base,amount,receipt.months};
    return rc;
}

int store_preview(sqlite3 *db, const Account *current, int day, enum Operation op,
                  int64_t amount, enum Basis basis, Entry *out)
{
    if (!db || !current || !out || current->last_request>=INT64_MAX) return BAD_INPUT;
    if (run(db,"BEGIN")) return DB_ERROR;
    Entry next;
    int rc=propose(db,current->id,current->revision,current->last_request+1,
                   day,current->cut,op,amount,basis,&next);
    rc=finish(db,rc);
    if (!rc) { *out=next; out->account.cut=current->cut; }
    return rc;
}

static bool same_entry(const Entry *x,const Entry *y)
{
    const Account *a=&x->account,*b=&y->account;
    const Plan *p=&a->plan,*q=&b->plan;
    return a->id==b->id && a->revision==b->revision && a->last_request==b->last_request &&
        a->last_day==b->last_day && x->op==y->op && (x->basis==PAID_END)==(y->basis==PAID_END) &&
        x->base_revision==y->base_revision && x->amount==y->amount && x->months==y->months &&
        p->fee==q->fee && p->credit==q->credit && p->end==q->end && p->anchor==q->anchor &&
        p->grace==q->grace && p->forced==q->forced && p->blocked==q->blocked;
}

/* Bind the reviewed customer profile and ledger to the same write lock.
 * A retirement or reassignment cannot race this check and the append. */
static int active_profile(sqlite3 *db,uint64_t id,uint64_t version)
{
    sqlite3_stmt *q=NULL;
    const char *sql="SELECT version FROM customer WHERE id=?1 AND retired=0";
    if (sqlite3_prepare_v2(db,sql,-1,&q,NULL)!=SQLITE_OK) return DB_ERROR;
    int rc=DB_ERROR;
    if (!sqlite3_bind_int64(q,1,(sqlite3_int64)id)) {
        int step=sqlite3_step(q);
        if (step==SQLITE_DONE) rc=MISSING;
        if (step==SQLITE_ROW) rc=(uint64_t)sqlite3_column_int64(q,0)==version ? OK : STALE;
    }
    return sqlite3_finalize(q)==SQLITE_OK ? rc : DB_ERROR;
}

int store_confirm(sqlite3 *db, const Entry *review, uint64_t profile_version,
                  int day, Entry *out, bool *duplicate)
{
    return store_confirm_with(db,review,profile_version,day,out,duplicate,NULL,NULL);
}

int store_confirm_with(sqlite3 *db,const Entry *review,uint64_t profile_version,
                       int day,Entry *out,bool *duplicate,ReceiptHook hook,const void *context)
{
    if (!db || !review || !out || !duplicate) return BAD_INPUT;
    const Account *a=&review->account;
    if (!valid_id(a->id) || !valid_id(a->revision) || !valid_id(a->last_request))
        return BAD_INPUT;
    if (run(db,"BEGIN IMMEDIATE")) return DB_ERROR;
    Entry next;
    int rc=active_profile(db,a->id,profile_version);
    if (rc) return finish(db,rc);
    rc=read_entry(db,a->id,(int64_t)a->revision,&next);
    if (rc) return finish(db,rc);
    bool exists=next.account.revision==a->revision;
    if (!exists) {
        if (a->last_day!=day) return finish(db,STALE);
        rc=propose(db,a->id,a->revision-1,a->last_request,day,a->cut,review->op,
                   review->amount,review->basis,&next);
        if (rc) return finish(db,rc);
    }
    if (!same_entry(&next,review)) return finish(db,STALE);
    if (!exists) rc=append(db,next);
    if (!rc && hook) rc=hook(db,&next,exists,context);
    rc=finish(db,rc);
    if (!rc) {
        *out=next;
        *duplicate=exists;
    }
    return rc;
}

int store_apply(sqlite3 *db, uint64_t id, uint64_t expected, uint64_t request,
                int day, enum Operation op, int64_t amount, enum Basis basis,
                Entry *out)
{
    if (!db || !out || !valid_id(id) || !valid_id(request) ||
        (op!=PAY && op!=CORRECT && op!=UNDO) ||
        (op==UNDO && (amount || basis!=AUTO))) return BAD_INPUT;
    if (run(db,"BEGIN IMMEDIATE")) return DB_ERROR;
    Entry next;
    int rc=propose(db,id,expected,request,day,0,op,amount,basis,&next);
    if (!rc) rc=append(db,next);
    rc=finish(db,rc);
    if (!rc) *out=next;
    return rc;
}

static int write_plan(sqlite3 *db,uint64_t id,uint64_t profile_version,uint64_t revision,
               int day,Plan requested,bool settled)
{
    if (!db || !valid_id(id) || revision>=INT64_MAX) return BAD_INPUT;
    int rc=active_profile(db,id,profile_version);
    Entry latest;
    if (!rc) rc=store_latest(db,id,&latest);
    if (rc) return rc;
    Account a=latest.account;
    if (a.revision!=revision) return STALE;
    if (a.last_request>=INT64_MAX) return RANGE_ERROR;
    if (day<a.last_day) return CLOCK_BACK;
    if (settled) {
        /* Credit may only turn into the months that it pays for. */
        if (requested.fee!=a.plan.fee || requested.credit>a.plan.credit ||
            (requested.credit!=a.plan.credit && requested.credit!=a.plan.credit%a.plan.fee)) return BAD_INPUT;
    } else {
        requested.credit=a.plan.credit;
        requested.anchor=requested.end==a.plan.end ? a.plan.anchor : requested.end%100;
    }
    if (billing_state(&requested,day)==INVALID) return BAD_INPUT;
    a.plan=requested;
    a.last_day=day;
    a.last_request++;
    a.revision++;
    return append(db,(Entry){a,POLICY,AUTO,revision,0,0});
}

int store_plan(sqlite3 *db,uint64_t id,uint64_t profile_version,uint64_t revision,
               int day,Plan requested)
{
    if (!db) return BAD_INPUT;
    if (run(db,"BEGIN IMMEDIATE")) return DB_ERROR;
    return finish(db,write_plan(db,id,profile_version,revision,day,requested,false));
}

int store_postpone(sqlite3 *db,uint64_t id,uint64_t profile_version,uint64_t revision,
                   int day,Plan reviewed)
{
    if (!db) return BAD_INPUT;
    if (run(db,"BEGIN IMMEDIATE")) return DB_ERROR;
    return finish(db,write_plan(db,id,profile_version,revision,day,reviewed,true));
}

/* All customers are checked again under the same lock. The immutable ledger
 * holds both sides of each change. A batch only needs the resulting keys. */
int store_batch(sqlite3 *db,const PlanEdit *edits,int count,int day)
{
    if (!db || !edits || count<1 || count>PLAN_BATCH_MAX) return BAD_INPUT;
    if (run(db,"BEGIN IMMEDIATE")) return DB_ERROR;
    if (sqlite3_table_column_metadata(db,"main","plan_batch",NULL,NULL,NULL,NULL,NULL,NULL)!=SQLITE_OK &&
        run(db,PLAN_LOG)) return finish(db,DB_ERROR);
    sqlite3_stmt *q=NULL;
    if (sqlite3_prepare_v2(db,"SELECT coalesce(max(batch),0) FROM plan_batch",-1,&q,NULL)) return finish(db,DB_ERROR);
    int64_t last=sqlite3_step(q)==SQLITE_ROW ? sqlite3_column_int64(q,0) : -1;
    if (sqlite3_finalize(q) || last<0 || last==INT64_MAX) return finish(db,DB_ERROR);
    if (sqlite3_prepare_v2(db,"INSERT INTO plan_batch VALUES(?1,?2,?3,?4,?5)",-1,&q,NULL)) return finish(db,DB_ERROR);
    int rc=OK;
    for (int i=0;i<count && !rc;i++) {
        const PlanEdit *e=edits+i;
        Tariff t;
        rc=store_tariff(db,e->id,&t);
        if (rc) break;
        if (e->seq!=edits[0].seq || (!i && t.seq!=e->seq)) { rc=STALE; break; }
        int old=t.mode | (t.bill_day<<2) | (t.grace_day<<7);
        if (old!=e->rule) {
            rc=append_schedule(db,e->id,t.seq,day,e->rule&3,(e->rule>>2)&31,e->rule>>7);
            if (rc) break;
            t.seq++;
        }
        rc=write_plan(db,e->id,e->version,e->revision,day,e->plan,false);
        if (!rc && (sqlite3_bind_int64(q,1,last+1) || sqlite3_bind_int64(q,2,e->id) ||
            sqlite3_bind_int64(q,3,e->revision+1) || sqlite3_bind_int64(q,4,t.seq) ||
            sqlite3_bind_int(q,5,old) || sqlite3_step(q)!=SQLITE_DONE || sqlite3_reset(q))) rc=DB_ERROR;
    }
    if (sqlite3_finalize(q)) rc=DB_ERROR;
    return finish(db,rc);
}

/* An adjustment never becomes a cash receipt. A discount buys service in
 * exactly the same units as a regular payment. Removing credit is bounded
 * by the unspent balance, and a refund is separately identified. */
int store_journal(sqlite3 *db,Journal *j,bool save)
{
    if (!db || !j || j->kind<1 || j->kind>6 || j->amount<1 || j->amount>99999999 ||
        !j->memo[0] || !memchr(j->memo,0,sizeof j->memo) || j->day<20000101 || j->day>21991231 ||
        (j->kind==6 ? j->id!=0 : !valid_id(j->id))) return BAD_INPUT;
    if (run(db,save ? "BEGIN IMMEDIATE" : "BEGIN")) return DB_ERROR;
    int rc=OK;
    if (j->id) {
        Entry e;
        rc=active_profile(db,j->id,j->version);
        if (!rc) rc=store_latest(db,j->id,&e);
        if (rc) return finish(db,rc);
        Account a=e.account;
        if (a.revision!=j->rev || a.last_request>=INT64_MAX || a.revision>=INT64_MAX ||
            j->day<a.last_day || !a.plan.fee) return finish(db,STALE);
        Plan next=a.plan;
        if (j->kind==2 || j->kind==3) {
            if (j->amount>next.credit) return finish(db,BAD_INPUT);
            next.credit-=j->amount;
        } else if (j->kind==1) {
            if (j->amount>INT64_MAX-next.credit) return finish(db,RANGE_ERROR);
            next.credit+=j->amount;
        } else {
            int64_t due=0;
            int months;
            enum State state=billing_state(&a.plan,j->day);
            if ((state!=GRACE && state!=EXPIRED) || billing_total(&a,j->day,1,&due) ||
                j->amount>due || (j->kind==5 && j->amount!=due) ||
                billing_daily(&a,j->day,j->amount,&next,&months)) return finish(db,BAD_INPUT);
        }
        if (save && (j->after.credit!=next.credit || j->after.end!=next.end ||
            j->after.grace!=next.grace || j->after.anchor!=next.anchor)) return finish(db,STALE);
        j->after=next;
        if (save) {
            a.plan=next;
            a.last_day=j->day;
            a.last_request++;
            a.revision++;
            rc=append(db,(Entry){a,POLICY,AUTO,j->rev,0,0});
        }
    }
    if (!save || rc) return finish(db,rc);
    if (sqlite3_table_column_metadata(db,"main","journal",NULL,NULL,NULL,NULL,NULL,NULL)!=SQLITE_OK &&
        run(db,JOURNAL_SCHEMA)) return finish(db,DB_ERROR);
    sqlite3_stmt *q=NULL;
    if (sqlite3_prepare_v2(db,"INSERT INTO journal(owner,rev,day,kind,amount,memo) VALUES(?,?,?,?,?,?)",-1,&q,NULL))
        return finish(db,DB_ERROR);
    if (sqlite3_bind_int64(q,1,j->id) || sqlite3_bind_int64(q,2,j->id ? j->rev+1 : 0) ||
        sqlite3_bind_int(q,3,j->day) || sqlite3_bind_int(q,4,j->kind) || sqlite3_bind_int64(q,5,j->amount) ||
        sqlite3_bind_text(q,6,j->memo,-1,SQLITE_STATIC) || sqlite3_step(q)!=SQLITE_DONE) rc=DB_ERROR;
    if (sqlite3_finalize(q)) rc=DB_ERROR;
    return finish(db,rc);
}
