#include "rollup_internal.h"

static int exec(sqlite3 *db,const char *sql)
{
    return sqlite3_exec(db,sql,NULL,NULL,NULL);
}

int rollup_init(sqlite3 *db)
{
    if (!db || !sqlite3_get_autocommit(db)) return SQLITE_MISUSE;
    /* Device zero is the account total. STRICT rejects arithmetic promoted
     * to floating point on signed integer overflow. */
    int rc=exec(db,
        "PRAGMA synchronous=FULL;"
        "BEGIN IMMEDIATE;"
        "CREATE TABLE IF NOT EXISTS usage_cursor("
        "device INTEGER PRIMARY KEY,customer INTEGER NOT NULL,day INTEGER NOT NULL,"
        "epoch INTEGER NOT NULL,seq INTEGER NOT NULL,up INTEGER NOT NULL,down INTEGER NOT NULL) STRICT;"
        "CREATE TABLE IF NOT EXISTS usage_daily("
        "day INTEGER NOT NULL,customer INTEGER NOT NULL,device INTEGER NOT NULL,"
        "up INTEGER NOT NULL,down INTEGER NOT NULL,"
        "PRIMARY KEY(day,customer,device)) STRICT, WITHOUT ROWID;"
        "COMMIT;");
    if (rc && !sqlite3_get_autocommit(db)) exec(db,"ROLLBACK");
    return rc;
}

static int write_row(sqlite3_stmt *stmt,const sqlite3_int64 *values,int n)
{
    for (int i=0;i<n;i++) {
        int rc=sqlite3_bind_int64(stmt,i+1,values[i]);
        if (rc) return rc;
    }
    int rc=sqlite3_step(stmt);
    return rc==SQLITE_DONE ? sqlite3_reset(stmt) : rc;
}

static int record(sqlite3_stmt *read,sqlite3_stmt *save,sqlite3_stmt *add,
                  int day,DeviceReading row)
{
    UsageSample s=row.sample;
    if (!row.device || row.device>INT64_MAX || s.customer>INT64_MAX ||
        s.epoch>INT64_MAX || s.sequence>INT64_MAX || s.up>INT64_MAX || s.down>INT64_MAX)
        return SQLITE_RANGE;
    Usage delta={0};
    int rc=sqlite3_bind_int64(read,1,row.device);
    if (rc) return rc;
    rc=sqlite3_step(read);
    int previous=0;
    if (rc==SQLITE_ROW) {
        previous=sqlite3_column_int(read,0);
        delta.last=(UsageSample){sqlite3_column_int64(read,1),sqlite3_column_int64(read,2),
            sqlite3_column_int64(read,3),sqlite3_column_int64(read,4),sqlite3_column_int64(read,5)};
    } else if (rc!=SQLITE_DONE) return rc;
    rc=sqlite3_reset(read);
    if (rc) return rc;

    enum UsageResult result=usage_record(&delta,s);
    if (result==USAGE_REPEAT && previous==day) return SQLITE_OK;
    if (result!=USAGE_OK || day<previous) return SQLITE_CONSTRAINT;
    sqlite3_int64 cursor[]={row.device,s.customer,day,s.epoch,s.sequence,s.up,s.down};
    rc=write_row(save,cursor,7);
    if (rc) return rc;
    sqlite3_int64 bytes[]={day,s.customer,row.device,delta.uploaded,delta.downloaded};
    rc=write_row(add,bytes,5);
    if (rc) return rc;
    bytes[2]=0;
    return write_row(add,bytes,5);
}

int rollup_write(sqlite3 *db,int day,const DeviceReading *rows,size_t count)
{
    if (!db || !rows || !count || count>USAGE_BATCH || sqlite3_get_autocommit(db))
        return SQLITE_MISUSE;
    for (size_t i=0;i<count;i++)
        for (size_t j=0;j<i;j++)
            if (rows[i].device==rows[j].device) return SQLITE_CONSTRAINT;

    int rc;
    sqlite3_stmt *check=NULL,*read=NULL,*save=NULL,*add=NULL;
    rc=sqlite3_prepare_v2(db,
        "SELECT ?1>=coalesce(max(day),10000101) AND ?1<=99991231 AND "
        "strftime('%Y%m%d',printf('%04d-%02d-%02d',?1/10000,?1/100%100,?1%100),"
        "'+0 days')=printf('%08d',?1) FROM usage_daily",-1,&check,NULL);
    if (!rc) rc=sqlite3_bind_int(check,1,day);
    if (!rc) {
        rc=sqlite3_step(check);
        if (rc==SQLITE_ROW) rc=sqlite3_column_int(check,0) ? SQLITE_OK : SQLITE_CONSTRAINT;
    }
    sqlite3_finalize(check);
    if (!rc) rc=sqlite3_prepare_v2(db,
        "SELECT day,customer,epoch,seq,up,down FROM usage_cursor WHERE device=?",
        -1,&read,NULL);
    if (!rc) rc=sqlite3_prepare_v2(db,
        "INSERT INTO usage_cursor VALUES(?,?,?,?,?,?,?) ON CONFLICT(device) DO UPDATE SET "
        "day=excluded.day,epoch=excluded.epoch,seq=excluded.seq,up=excluded.up,down=excluded.down",
        -1,&save,NULL);
    if (!rc) rc=sqlite3_prepare_v2(db,
        "INSERT INTO usage_daily VALUES(?,?,?,?,?) ON CONFLICT(day,customer,device) DO UPDATE SET "
        "up=up+excluded.up,down=down+excluded.down",-1,&add,NULL);
    for (size_t i=0;!rc && i<count;i++) rc=record(read,save,add,day,rows[i]);
    sqlite3_finalize(read);
    sqlite3_finalize(save);
    sqlite3_finalize(add);
    return rc;
}

int rollup_apply(sqlite3 *db,int day,const DeviceReading *rows,size_t count)
{
    if (!db || !sqlite3_get_autocommit(db)) return SQLITE_MISUSE;
    int rc=exec(db,"BEGIN IMMEDIATE");
    if (rc) return rc;
    rc=rollup_write(db,day,rows,count);
    if (!rc) rc=exec(db,"COMMIT");
    if (rc && !sqlite3_get_autocommit(db)) exec(db,"ROLLBACK");
    return rc;
}
