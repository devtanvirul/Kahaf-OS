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
    int flags=SQLITE_OPEN_READWRITE | (initialize ? SQLITE_OPEN_CREATE : 0);
    if (sqlite3_open_v2(path,&db,flags,NULL)!=SQLITE_OK ||
        sqlite3_busy_timeout(db,2000)!=SQLITE_OK ||
        run(db,"PRAGMA foreign_keys=ON; PRAGMA synchronous=EXTRA; BEGIN IMMEDIATE"))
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
            Account a={p,id,v[0],v[1],v[2]};
            if (billing_state(&p,a.revision ? a.last_day : p.end)!=INVALID) {
                *out=(Entry){a,v[3],v[4],v[5],v[6],v[7]};
                rc=OK;
            }
        }
    }
    return sqlite3_finalize(s)==SQLITE_OK ? rc : DB_ERROR;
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

int store_latest(sqlite3 *db, uint64_t id, Entry *out)
{
    if (!db || !valid_id(id) || !out) return BAD_INPUT;
    return read_entry(db,id,INT64_MAX,out);
}

/* One row is both the immutable event and its resulting account snapshot. */
static int append(sqlite3 *db, Entry e)
{
    Account a=e.account;
    Plan p=a.plan;
    int64_t v[]={a.id,a.revision,a.last_request,a.last_day,e.op,e.basis,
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

int store_apply(sqlite3 *db, uint64_t id, uint64_t expected, uint64_t request,
                int day, enum Operation op, int64_t amount, enum Basis basis,
                Entry *out)
{
    if (!db || !out || !valid_id(id) || !valid_id(request) ||
        (op!=PAY && op!=CORRECT && op!=UNDO) ||
        (op==UNDO && (amount || basis!=AUTO))) return BAD_INPUT;
    if (run(db,"BEGIN IMMEDIATE")) return DB_ERROR;
    Entry prev;
    int rc=store_latest(db,id,&prev);
    if (rc) return finish(db,rc);
    Account a=prev.account;
    if (request<=a.last_request) return finish(db,REPLAY);
    if (expected!=a.revision) return finish(db,STALE);
    Receipt receipt={0};
    uint64_t base=expected;
    if (op==PAY) {
        rc=billing_pay(&a,request,day,amount,basis,&receipt);
    } else {
        if (prev.op!=PAY && prev.op!=CORRECT) return finish(db,STALE);
        base=prev.base_revision;
        Entry original;
        if (read_entry(db,id,base,&original) || original.account.revision!=base)
            return finish(db,DB_ERROR);
        Receipt old={original.account,a,prev.amount,prev.months};
        if (op==UNDO) rc=billing_undo(&a,request,day,&old);
        else rc=billing_correct(&a,request,day,&old,amount,basis,&receipt);
    }
    Entry next={a,op,basis,base,amount,receipt.months};
    if (!rc) rc=append(db,next);
    rc=finish(db,rc);
    if (!rc) *out=next;
    return rc;
}
