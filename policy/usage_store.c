#include "usage_store.h"
#include "scheduler.h"
#include <string.h>

/* Compare the complete scheduler schema, including constraints and index,
 * against the writer itself. A table-name count alone is insufficient. */
static bool schema(sqlite3 *db)
{
    sqlite3 *model=NULL;
    sqlite3_stmt *a=NULL,*b=NULL;
    const char *sql="SELECT sql FROM sqlite_schema WHERE name NOT GLOB 'sqlite_*' ORDER BY type,name";
    bool ok=!sqlite3_open(":memory:",&model) && !schedule_init(model) &&
        !sqlite3_prepare_v2(model,sql,-1,&a,NULL) && !sqlite3_prepare_v2(db,sql,-1,&b,NULL);
    while (ok) {
        int left=sqlite3_step(a),right=sqlite3_step(b);
        if (left==SQLITE_DONE && right==SQLITE_DONE) break;
        if (left!=SQLITE_ROW || right!=SQLITE_ROW) { ok=false; break; }
        const unsigned char *x=sqlite3_column_text(a,0),*y=sqlite3_column_text(b,0);
        int n=sqlite3_column_bytes(a,0);
        ok=x && y && n>0 && n==sqlite3_column_bytes(b,0) && !memcmp(x,y,(size_t)n);
    }
    sqlite3_finalize(a);
    sqlite3_finalize(b);
    if (model) sqlite3_close(model);
    return ok;
}

static int version(sqlite3 *db)
{
    sqlite3_stmt *q=NULL;
    const char *sql="SELECT application_id,user_version FROM pragma_application_id,"
        "pragma_user_version WHERE (SELECT journal_mode FROM pragma_journal_mode)='delete'";
    int v=-1;
    if (!sqlite3_prepare_v2(db,sql,-1,&q,NULL) && sqlite3_step(q)==SQLITE_ROW) {
        sqlite3_int64 app=sqlite3_column_int64(q,0),rev=sqlite3_column_int64(q,1);
        if (!app && !rev) v=0;
        if (app==0x4b555347 && rev==1) v=1; /* KUSG */
    }
    sqlite3_finalize(q);
    return v;
}

bool usage_current(sqlite3 *db)
{
    return db && version(db)==1 && schema(db);
}

bool usage_upgrade(sqlite3 *db)
{
    if (!db || !sqlite3_get_autocommit(db) || sqlite3_db_readonly(db,"main")!=0 ||
        sqlite3_exec(db,"PRAGMA synchronous=FULL; BEGIN IMMEDIATE",NULL,NULL,NULL)) return false;
    int v=version(db);
    bool ok=v>=0 && schema(db);
    if (ok && !v) {
        ok=!sqlite3_exec(db,"PRAGMA application_id=0x4b555347; PRAGMA user_version=1",NULL,NULL,NULL)
            && version(db)==1;
    }
    if (ok) ok=!sqlite3_exec(db,"COMMIT",NULL,NULL,NULL);
    if (!ok) sqlite3_exec(db,"ROLLBACK",NULL,NULL,NULL);
    return ok;
}
