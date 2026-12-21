#include "rates.h"
#include <stddef.h>
#include <limits.h>

/* Separate from money and access revisions. Rate changes do not close
 * the latest payment's correction window. Zero means unlimited. */
int rates_init(sqlite3 *db)
{
    return sqlite3_exec(db,
        "CREATE TABLE IF NOT EXISTS customer_rates("
        "owner INTEGER NOT NULL REFERENCES customer(id),rev INTEGER NOT NULL CHECK(rev>0),"
        "day INTEGER NOT NULL,down INTEGER NOT NULL CHECK(down BETWEEN 0 AND 9999),"
        "up INTEGER NOT NULL CHECK(up BETWEEN 0 AND 9999),"
        "priority INTEGER NOT NULL CHECK(priority BETWEEN 0 AND 2),"
        "PRIMARY KEY(owner,rev)) STRICT, WITHOUT ROWID",NULL,NULL,NULL) ? DB_ERROR : OK;
}

static bool valid(const Rates *r)
{
    Plan calendar={.end=r->day,.anchor=1};
    return r->down>=0 && r->down<=9999 && r->up>=0 && r->up<=9999 &&
        r->priority>=0 && r->priority<=2 && billing_state(&calendar,r->day)!=INVALID;
}

int rates_latest(sqlite3 *db,sqlite3_int64 owner,Rates *out)
{
    if (!db || owner<=0 || !out) return BAD_INPUT;
    sqlite3_stmt *q=NULL;
    if (sqlite3_prepare_v2(db,"SELECT rev,day,down,up,priority FROM customer_rates "
        "WHERE owner=? ORDER BY rev DESC LIMIT 1",-1,&q,NULL)) return DB_ERROR;
    int step=sqlite3_bind_int64(q,1,owner) ? -1 : sqlite3_step(q);
    int rc=DB_ERROR;
    if (step==SQLITE_DONE) {
        *out=(Rates){0};
        rc=OK;
    } else if (step==SQLITE_ROW) {
        Rates r={sqlite3_column_int64(q,0),sqlite3_column_int(q,1),sqlite3_column_int(q,2),
                 sqlite3_column_int(q,3),sqlite3_column_int(q,4)};
        if (r.revision>0 && valid(&r)) {
            *out=r;
            rc=OK;
        }
    }
    return sqlite3_finalize(q) ? DB_ERROR : rc;
}

int rates_check(sqlite3 *db,sqlite3_int64 owner,sqlite3_int64 version,const Rates *r)
{
    if (!r || !valid(r) || r->revision<0 || r->revision==INT64_MAX) return BAD_INPUT;
    Profile p;
    Rates old;
    int rc=registry_profile(db,owner,&p);
    if (!rc) rc=rates_latest(db,owner,&old);
    if (rc) return rc;
    if (version!=p.version || r->revision!=old.revision) return STALE;
    if (r->day<old.day) return CLOCK_BACK;
    if (r->down==old.down && r->up==old.up && r->priority==old.priority) return BAD_INPUT;
    return OK;
}

int rates_append(sqlite3 *db,sqlite3_int64 owner,sqlite3_int64 version,const Rates *r)
{
    if (!db || sqlite3_exec(db,"BEGIN IMMEDIATE",NULL,NULL,NULL)) return DB_ERROR;
    int rc=rates_check(db,owner,version,r);
    if (!rc) {
        sqlite3_stmt *q=NULL;
        if (sqlite3_prepare_v2(db,"INSERT INTO customer_rates(owner,rev,day,down,up,priority)"
            " VALUES(?,?,?,?,?,?)",-1,&q,NULL) ||
            sqlite3_bind_int64(q,1,owner) || sqlite3_bind_int64(q,2,r->revision+1) ||
            sqlite3_bind_int(q,3,r->day) || sqlite3_bind_int(q,4,r->down) ||
            sqlite3_bind_int(q,5,r->up) || sqlite3_bind_int(q,6,r->priority) ||
            sqlite3_step(q)!=SQLITE_DONE || sqlite3_changes(db)!=1) rc=DB_ERROR;
        if (sqlite3_finalize(q)) rc=DB_ERROR;
    }
    if (!rc && sqlite3_exec(db,"COMMIT",NULL,NULL,NULL)) rc=DB_ERROR;
    if (rc) sqlite3_exec(db,"ROLLBACK",NULL,NULL,NULL);
    return rc;
}
