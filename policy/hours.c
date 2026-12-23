#include "hours.h"
#include <stddef.h>

bool hours_known(sqlite3 *db)
{
    sqlite3_stmt *q=NULL;
    bool ok=!sqlite3_prepare_v2(db,"SELECT 1 FROM pragma_application_id,pragma_user_version "
        "WHERE application_id=1263030101 AND user_version=1 AND (SELECT count(*) FROM sqlite_schema)=1 AND "
        "EXISTS(SELECT 1 FROM sqlite_schema WHERE type='table' AND name='hour')",-1,&q,NULL) &&
        sqlite3_step(q)==SQLITE_ROW;
    return !sqlite3_finalize(q) && ok;
}
