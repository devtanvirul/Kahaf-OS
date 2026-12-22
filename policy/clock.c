#define _DEFAULT_SOURCE
#include "clock.h"
#include "clock_rule.h"
#include <stdio.h>

bool clock_disciplined(void)
{
    int status;
#ifdef CLOCK_TEST_STATUS
    /* Test builds only. The package never defines this path. */
    FILE *file=fopen(CLOCK_TEST_STATUS,"r");
    if (!file) return false;
    bool ok=fscanf(file,"%d",&status)==1;
    fclose(file);
    if (!ok) return false;
#else
    struct timex t={.modes=0};
    if (adjtimex(&t)<0) return false;
    status=t.status;
#endif
    return clock_rule(status);
}

int clock_latest(sqlite3 *db)
{
    sqlite3_stmt *s=NULL;
    if (sqlite3_prepare_v2(db,"SELECT coalesce(max(day),0) FROM (SELECT max(day) day FROM ledger "
        "UNION ALL SELECT max(day) FROM audit UNION ALL SELECT max(day) FROM customer_rates)",
        -1,&s,NULL)) return -1;
    int day=sqlite3_step(s)==SQLITE_ROW ? sqlite3_column_int(s,0) : -1;
    return sqlite3_finalize(s) ? -1 : day;
}

enum ClockState clock_state(bool disciplined,int today,int latest)
{
    if (!disciplined) return CLOCK_UNSET;
    return today<latest ? CLOCK_EARLY : CLOCK_READY;
}
