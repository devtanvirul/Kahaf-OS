#define _DEFAULT_SOURCE
#include "clock.h"
#include <stdio.h>
#include <sys/timex.h>

/* The kernel starts with STA_UNSYNC and without STA_PLL. BusyBox ntpd sets
 * STA_PLL on its first small correction but leaves maxerror at its limit, so
 * the kernel raises STA_UNSYNC again within a second. STA_PLL stays until a
 * reboot. Other daemons may skip STA_PLL and clear STA_UNSYNC instead. */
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
    if (status&STA_CLOCKERR) return false;
    return (status&STA_PLL) || !(status&STA_UNSYNC);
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
