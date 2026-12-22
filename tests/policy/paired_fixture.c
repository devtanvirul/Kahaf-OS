#include "../../policy/pair.h"
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <time.h>
#include <assert.h>
#include <stdio.h>

#include "../../policy/scheduler.h"
#include "../../policy/usage_store.h"

static int veto(void *p) { (void)p; return 1; }

static sqlite3_int64 scalar(sqlite3 *db,const char *sql)
{
    sqlite3_stmt *s=NULL;
    assert(!sqlite3_prepare_v2(db,sql,-1,&s,NULL) && sqlite3_step(s)==SQLITE_ROW);
    sqlite3_int64 v=sqlite3_column_int64(s,0);
    assert(!sqlite3_finalize(s));
    return v;
}

static int cut(void *p) { (void)p; _exit(71); }

/* Fork before opening any SQLite connection. Each child uses the same
 * disposable destination, without inheriting a parent transaction. */
static void interruption(time_t now)
{
    for (int committed=0;committed<=1;committed++) {
        pid_t pid=fork();
        assert(pid>=0);
        if (!pid) {
            sqlite3 *src=NULL,*reg=NULL,*dst=NULL;
            int flags=SQLITE_OPEN_READONLY|SQLITE_OPEN_NOFOLLOW;
            assert(!sqlite3_open_v2("usage.db",&src,flags,NULL));
            assert(!sqlite3_open_v2("billing.db",&reg,flags,NULL));
            assert(!sqlite3_open("cut.db",&dst));
            if (!committed) {
                assert(!schedule_init(dst) && usage_upgrade(dst));
                sqlite3_commit_hook(dst,cut,NULL);
            }
            TrafficSelection row={2,1};
            TrafficImpact v;
            assert(!history_retain(src,reg,dst,now,SELECT_DEVICES,&row,1,&v));
            _exit(72);
        }
        int status=0;
        assert(waitpid(pid,&status,0)==pid && WIFEXITED(status) && WEXITSTATUS(status)==71+committed);
        sqlite3 *db=NULL;
        assert(!sqlite3_open_v2("cut.db",&db,SQLITE_OPEN_READWRITE|SQLITE_OPEN_NOFOLLOW,NULL));
        assert(usage_current(db));
        assert(scalar(db,"SELECT count(*) FROM usage_daily")==7*committed);
        assert(!scalar(db,"SELECT count(*) FROM usage_daily WHERE device=2"));
        if (committed) {
            assert(scalar(db,"SELECT up FROM usage_daily WHERE device=0")==9007199254741012LL);
            assert(scalar(db,"SELECT down FROM usage_daily WHERE device=0")==60);
            assert(scalar(db,"SELECT count(*) FROM usage_daily WHERE device=9007199254740993")==1);
        }
        assert(!sqlite3_close(db));
    }
    puts("PASS retained traffic process interruption before and after commit, exact retry");
}

static void retained(sqlite3 *src,sqlite3 *reg,time_t now,const TrafficSelection *rows)
{
    sqlite3 *dst=NULL;
    TrafficImpact result={.remaining_up=42};
    assert(!sqlite3_open("retained.db",&dst) && !schedule_init(dst) && usage_upgrade(dst));
    assert(history_retain(src,reg,dst,now,SELECT_DEVICES,NULL,0,&result)==SQLITE_MISUSE);
    sqlite3_commit_hook(dst,veto,NULL);
    assert(history_retain(src,reg,dst,now,SELECT_DEVICES,rows,2,&result)!=SQLITE_OK);
    sqlite3_commit_hook(dst,NULL,NULL);
    assert(result.remaining_up==42 && sqlite3_get_autocommit(dst));
    assert(!scalar(dst,"SELECT count(*) FROM usage_daily"));
    assert(!history_retain(src,reg,dst,now,ALL_TRAFFIC,NULL,0,&result));
    assert(!result.remaining_up && !result.remaining_down && result.removed_days==1);
    assert(!scalar(dst,"SELECT count(*) FROM usage_daily"));
    assert(!history_retain(src,reg,dst,now,SELECT_DEVICES,rows,2,&result));
    assert(result.remaining_up==19 && result.remaining_down==50 && result.adjusted_days==1);
    assert(scalar(dst,"SELECT count(*) FROM usage_daily")==6);
    assert(scalar(dst,"SELECT up FROM usage_daily WHERE device=0")==19);
    assert(scalar(dst,"SELECT down FROM usage_daily WHERE device=0")==50);
    assert(scalar(dst,"SELECT count(*) FROM usage_daily WHERE device IN (1,3,4,5,6) "
                      "AND customer=1 AND up=device AND down=10")==5);
    assert(!scalar(dst,"SELECT count(*) FROM usage_cursor") && !scalar(dst,"SELECT count(*) FROM usage_source"));
    assert(history_retain(src,reg,dst,now,ALL_TRAFFIC,NULL,0,&result)==SQLITE_CONSTRAINT);
    assert(scalar(dst,"SELECT count(*) FROM usage_daily")==6);
    assert(!sqlite3_close(dst));
    puts("PASS offline retained traffic, rebuilt account, full scope, veto rollback and retry");
}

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
    retained(src,reg,now,rows);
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
    interruption(now);
    preview(now);
    TrafficSelection selection={2,1};
    TrafficReview *scope=NULL;
    TrafficImpact v;
    assert(!traffic_review(SELECT_DEVICES,&selection,1,now,&scope,&v));
    assert(v.affected.up==2 && v.remaining_down==60);
    selection.device=1;
    v.affected.up=0;
    assert(!traffic_stage(scope,now) && traffic_stage(scope,now)==BAD_INPUT);
    traffic_close(scope);
    assert(!traffic_review(ALL_TRAFFIC,NULL,0,now,&scope,&v));
    assert(traffic_stage(scope,now)!=OK && traffic_stage(scope,now)==BAD_INPUT);
    traffic_close(scope);
    PairReview *kept=NULL;
    PairImpact checked;
    assert(!pair_review("retained-pair",now,&kept,&checked));
    assert(checked.saved.up==9007199254741012ULL && checked.saved.down==60);
    assert(checked.devices.removed==1 && !checked.devices.changed && checked.accounts.changed==1);
    assert(checked.billing.current_taka==checked.billing.candidate_taka &&
           !checked.billing.customers.changed && !checked.billing.devices.changed);
    assert(!pair_recheck(kept,now));
    pair_close(kept);
    puts("PASS frozen scoped review, one-use paired staging, original billing and collision refusal");
    if (pair_snapshot("paired-copy",now,&summary)!=OK) return 1;
    PairReview *review=NULL;
    PairImpact impact;
    if (pair_review("paired-copy",now,&review,&impact)) return 1;
    int rc=pair_recheck(review,now);
    pair_close(review);
    return rc || impact.current.up!=9007199254741014ULL || impact.saved.up!=impact.current.up ||
        impact.current.down!=70 || impact.saved.down!=70 || impact.saved.days_by_customer!=1;
}
