#include "epoch6.h"

/* Only the trusted launcher initializes a new workspace. A missing row or
 * damaged state during normal operation must never trigger reinitialization. */
int epoch6_init(sqlite3 *state)
{
    if (!state || !sqlite3_get_autocommit(state)) return BAD_INPUT;
    if (!sqlite3_exec(state,
        "BEGIN IMMEDIATE;"
        "CREATE TABLE fence6(id INTEGER PRIMARY KEY CHECK(id=1),"
        "epoch INTEGER NOT NULL CHECK(epoch>=0),"
        "rev INTEGER NOT NULL CHECK(rev>=0),"
        "stamp INTEGER NOT NULL CHECK(stamp>=0)) STRICT;"
        "INSERT INTO fence6 VALUES(1,0,0,0);COMMIT;",NULL,NULL,NULL)) return OK;
    sqlite3_exec(state,"ROLLBACK",NULL,NULL,NULL);
    return DB_ERROR;
}

/* Single publisher. A committed generation is consumed even if publication
 * later fails. No queue or address is reconstructed from this metadata. */
static int advance(sqlite3 *db,sqlite3_int64 *epoch,sqlite3_int64 stamp,sqlite3_int64 rev)
{
    if (!db || !sqlite3_get_autocommit(db)) return BAD_INPUT;
    sqlite3_stmt *s=NULL;
    const char *sql=rev ?
        "UPDATE fence6 SET stamp=?1,rev=?2 WHERE id=1 AND stamp<=?1 AND rev<?2 AND epoch=?3 RETURNING epoch" :
        "UPDATE fence6 SET stamp=?1,rev=0,epoch=epoch+1 WHERE id=1 AND stamp<=?1 AND epoch<9223372036854775807 RETURNING epoch";
    if (sqlite3_prepare_v2(db,sql,-1,&s,NULL)!=SQLITE_OK) return DB_ERROR;
    int rc=DB_ERROR;
    sqlite3_int64 next=0;
    if (!sqlite3_bind_int64(s,1,stamp) &&
        (!rev || (!sqlite3_bind_int64(s,2,rev) && !sqlite3_bind_int64(s,3,*epoch)))) {
        int step=sqlite3_step(s);
        if (step==SQLITE_DONE) rc=STALE;
        if (step==SQLITE_ROW) {
            next=sqlite3_column_int64(s,0);
            if (next>0 && sqlite3_step(s)==SQLITE_DONE) rc=OK;
        }
    }
    if (sqlite3_finalize(s)!=SQLITE_OK) return DB_ERROR;
    if (!rc) *epoch=next;
    return rc;
}

int epoch6_start(sqlite3 *state,uint64_t now,sqlite3_int64 *epoch)
{
    if (!epoch || !now || now>INT64_MAX) return BAD_INPUT;
    *epoch=0;
    return advance(state,epoch,(sqlite3_int64)now,0);
}

int epoch6_apply(sqlite3 *state,sqlite3_int64 epoch,ShapingFeed6 *feed,
                 ShapingEvidence *e,uint64_t revision,uint64_t observed,
                 const Binding6 *rows,size_t count)
{
    if (!e) return BAD_INPUT;
    e->count=0;
    e->v6=NULL;
    if (!feed || epoch<=0 || !revision || revision>INT64_MAX ||
        observed!=e->now || !observed || observed>INT64_MAX) return BAD_INPUT;
    int rc=advance(state,&epoch,(sqlite3_int64)observed,(sqlite3_int64)revision);
    if (rc) return rc;
    return shaping_receive6(feed,e,revision,observed,rows,count);
}
