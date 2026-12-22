#include "../../policy/pair.h"
#include <sys/stat.h>
#include <time.h>
#include <assert.h>
#include <stdio.h>

static void preview(time_t now)
{
    sqlite3 *reg=NULL,*src=NULL;
    int flags=SQLITE_OPEN_READONLY|SQLITE_OPEN_NOFOLLOW;
    assert(!sqlite3_open_v2("billing.db",&reg,flags,NULL));
    assert(!sqlite3_open_v2("usage.db",&src,flags,NULL));
    const sqlite3_int64 big=9007199254740993LL;
    /* Device 2 is detached. Device 8 has its old MAC and no history.
     * The large ID remains independently tracked after replacement. */
    TrafficSelection rows[]={{2,1},{big,1}},fresh={8,1},wrong={2,big};
    TrafficImpact v={0};
    assert(history_preview(src,reg,now,SELECT_DEVICES,NULL,0,&v)==SQLITE_MISUSE);
    assert(history_preview(src,reg,now,ALL_TRAFFIC,rows,2,&v)==SQLITE_MISUSE);
    assert(history_preview(src,reg,now,SELECT_DEVICES,&wrong,1,&v)==SQLITE_NOTFOUND);
    assert(history_preview(src,reg,now,SELECT_DEVICES,rows,257,&v)==SQLITE_MISUSE);
    assert(!history_preview(src,reg,now,SELECT_DEVICES,&fresh,1,&v));
    assert(!v.affected.device_rows && v.remaining_down==70 && v.remaining_up==9007199254741014ULL);
    assert(!history_preview(src,reg,now,SELECT_DEVICES,rows,1,&v));
    assert(v.affected.device_rows==1 && v.affected.up==2 && v.affected.down==10 &&
           v.adjusted_days==1 && !v.removed_days && v.remaining_down==60);
    assert(!history_preview(src,reg,now,SELECT_DEVICES,rows,2,&v));
    assert(v.affected.days_by_customer==1 && v.affected.device_rows==2 &&
           v.affected.up==9007199254740995ULL && v.affected.down==20 &&
           v.adjusted_days==1 && v.remaining_up==19 && v.remaining_down==50);
    rows[1]=rows[0];
    assert(history_preview(src,reg,now,SELECT_DEVICES,rows,2,&v)==SQLITE_RANGE);
    assert(!history_preview(src,reg,now,ALL_TRAFFIC,NULL,0,&v));
    assert(v.affected.up==9007199254741014ULL && v.affected.down==70 &&
           v.affected.device_rows==7 && v.removed_days==1 && !v.adjusted_days &&
           !v.remaining_up && !v.remaining_down);
    assert(!sqlite3_total_changes(src) && !sqlite3_total_changes(reg));
    assert(!sqlite3_close(src) && !sqlite3_close(reg));
    puts("PASS scoped traffic preview, detached and replacement identities, exact bulk impact and no writes");
}

int main(void)
{
    umask(0077);
    HistorySummary summary;
    time_t now=time(NULL);
    preview(now);
    if (pair_snapshot("paired-copy",now,&summary)!=OK) return 1;
    PairReview *review=NULL;
    PairImpact impact;
    if (pair_review("paired-copy",now,&review,&impact)) return 1;
    int rc=pair_recheck(review,now);
    pair_close(review);
    return rc || impact.current.up!=9007199254741014ULL || impact.saved.up!=impact.current.up ||
        impact.current.down!=70 || impact.saved.down!=70 || impact.saved.days_by_customer!=1;
}
