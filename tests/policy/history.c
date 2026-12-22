#define _POSIX_C_SOURCE 200809L
#include "../../policy/pair.h"
#include "../../policy/scheduler.h"
#include "../../policy/usage_store.h"
#include "../../backend/registry.h"
#include <assert.h>
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>

void stage_loss(sqlite3_int64 stamp);
void rehearse(sqlite3 *db,sqlite3 *traffic,sqlite3_int64 stamp);

static void sql(sqlite3 *db,const char *query)
{
    assert(!sqlite3_exec(db,query,NULL,NULL,NULL));
}

static sqlite3_int64 scalar(sqlite3 *db,const char *query)
{
    sqlite3_stmt *s=NULL;
    assert(!sqlite3_prepare_v2(db,query,-1,&s,NULL) && sqlite3_step(s)==SQLITE_ROW);
    sqlite3_int64 v=sqlite3_column_int64(s,0);
    assert(!sqlite3_finalize(s));
    return v;
}

static sqlite3 *fresh(const char *path)
{
    sqlite3 *db=NULL;
    assert(!sqlite3_open(path,&db) && !schedule_init(db) && usage_upgrade(db));
    return db;
}

static sqlite3 *reader(const char *path)
{
    sqlite3 *db=NULL;
    assert(!sqlite3_open_v2(path,&db,SQLITE_OPEN_READONLY|SQLITE_OPEN_NOFOLLOW,NULL));
    return db;
}

static const sqlite3_int64 stamp=1798739900;
static int move_registry(void *context)
{
    int *moved=context;
    if (!*moved) {
        assert(!rename("backup/ledger.db","backup/displaced"));
        *moved=1;
    }
    return 0;
}

static int veto(void *arg) { (void)arg; return 1; }

int main(int argc,char **argv)
{
    umask(0077);
    assert(argc==2 && !mkdir(argv[1],0700) && !chdir(argv[1]));
    sqlite3 *db=NULL;
    assert(!store_open("registry",true,&db) && !registry_upgrade(db));
    const char *mac="02ABCD000001";
    ChangeSet c={ENROLL,1,0,1,0,20261231,"History","",NULL,3,
                 {20261231,31,5,500,0,false,false}};
    assert(!registry_change(db,&c));
    c.change=ATTACH;
    c.expected=1;
    c.request=2;
    c.device=11;
    c.mac=mac;
    assert(!registry_change(db,&c) && !sqlite3_close(db));
    sqlite3 *reg=reader("registry"),*src=fresh("usage"),*dst=fresh("archive");
    Counter row={11,2,mac,1,1,0,0};
    assert(!collect_usage(src,reg,stamp-5,&row,1));
    row.sequence++;
    row.up=9007199254740993ULL;
    row.down=55;
    assert(!collect_usage(src,reg,stamp,&row,1));
    sqlite3 *ro=reader("usage");
    HistorySummary h={0};
    TrafficImpact v={0};
    TrafficSelection item={11,1};
    assert(history_preview(src,reg,stamp,SELECT_DEVICES,&item,1,&v)==SQLITE_MISUSE);
    assert(!history_preview(ro,reg,stamp,SELECT_DEVICES,&item,1,&v));
    assert(v.affected.up==row.up && v.affected.down==55 && v.affected.device_rows==1 &&
           v.removed_days==1 && !v.adjusted_days && !v.remaining_up && !v.remaining_down);
    assert(history_copy(src,reg,dst,stamp,&h)==SQLITE_MISUSE);
    assert(history_copy(ro,reg,dst,stamp-1,&h)==SQLITE_CONSTRAINT);
    assert(history_copy(ro,reg,dst,stamp+3600,&h)==SQLITE_CONSTRAINT);
    sql(src,"INSERT INTO usage_retired VALUES(11,2)");
    assert(history_copy(ro,reg,dst,stamp,&h)==SQLITE_CONSTRAINT);
    sql(src,"DELETE FROM usage_retired;INSERT INTO usage_pending VALUES(11,2,'02ABCD000001',1,3,1,2,1798739901,1)");
    assert(history_copy(ro,reg,dst,stamp,&h)==SQLITE_CONSTRAINT);
    assert(history_preview(ro,reg,stamp,ALL_TRAFFIC,NULL,0,&v)==SQLITE_CONSTRAINT);
    assert(history_retain(ro,reg,dst,stamp,ALL_TRAFFIC,NULL,0,&v)==SQLITE_CONSTRAINT);
    assert(v.affected.down==55 && !scalar(dst,"SELECT count(*) FROM usage_daily"));
    sql(src,"DELETE FROM usage_pending;UPDATE usage_daily SET down=56 WHERE device=0");
    assert(history_copy(ro,reg,dst,stamp,&h)==SQLITE_CONSTRAINT);
    assert(history_preview(ro,reg,stamp,SELECT_DEVICES,&item,1,&v)==SQLITE_CONSTRAINT);
    assert(history_retain(ro,reg,dst,stamp,SELECT_DEVICES,&item,1,&v)==SQLITE_CONSTRAINT);
    assert(!scalar(dst,"SELECT count(*) FROM usage_daily"));
    assert(v.affected.down==55 && sqlite3_get_autocommit(ro) && sqlite3_get_autocommit(reg));
    sql(src,"UPDATE usage_daily SET down=55 WHERE device=0;UPDATE usage_daily SET device=12 WHERE device=11");
    assert(history_copy(ro,reg,dst,stamp,&h)==SQLITE_CONSTRAINT);
    sql(src,"UPDATE usage_daily SET device=11 WHERE device=12;UPDATE usage_daily SET day=20260230");
    assert(history_copy(ro,reg,dst,stamp,&h)==SQLITE_CONSTRAINT);
    sql(src,"UPDATE usage_daily SET day=20261231");
    sql(src,"CREATE TABLE unexpected(id INTEGER)");
    assert(history_copy(ro,reg,dst,stamp,&h)==SQLITE_CONSTRAINT);
    sql(src,"DROP TABLE unexpected");
    sql(src,"BEGIN IMMEDIATE;UPDATE usage_daily SET up=8");
    sqlite3_commit_hook(dst,veto,NULL);
    assert(history_copy(ro,reg,dst,stamp,&h)!=SQLITE_OK && !h.up);
    sqlite3_commit_hook(dst,NULL,NULL);
    assert(!scalar(dst,"SELECT count(*) FROM usage_daily"));
    assert(!history_copy(ro,reg,dst,stamp,&h));
    sql(src,"ROLLBACK");
    assert(h.device_rows==1 && h.days_by_customer==1 && h.up==row.up &&
           h.down==55 && h.first==20261231 && h.last==h.first);
    assert(history_copy(ro,reg,dst,stamp,&h)==SQLITE_CONSTRAINT);
    assert(!sqlite3_close(dst) && !sqlite3_close(ro));
    sqlite3 *archive=reader("archive"),*cold=fresh("cold");
    assert(!history_copy(archive,reg,cold,stamp,&h));
    assert(!scalar(cold,"SELECT count(*) FROM usage_cursor"));
    assert(!scalar(cold,"SELECT count(*) FROM usage_source"));
    assert(collect_usage(cold,reg,stamp+1,&row,1)==SQLITE_CONSTRAINT);
    row.sequence=1;
    row.up=row.down=0;
    assert(!collect_usage(cold,reg,stamp+1,&row,1));
    row.sequence=2;
    row.up=7;
    row.down=3;
    assert(!collect_usage(cold,reg,stamp+2,&row,1));
    assert(!collect_usage(cold,reg,stamp+2,&row,1));
    assert(scalar(cold,"SELECT up FROM usage_daily WHERE device=0")==9007199254741000LL);
    assert(scalar(cold,"SELECT down FROM usage_daily WHERE device=11")==58);
    assert(scalar(archive,"SELECT down FROM usage_daily WHERE device=11")==55);
    assert(!sqlite3_close(archive) && !sqlite3_close(cold) && !sqlite3_close(src) && !sqlite3_close(reg));
    assert(!rename("registry","billing.db") && !rename("usage","usage.db"));
    assert(!store_open("billing.db",false,&db));
    sqlite3 *traffic=NULL;
    assert(!sqlite3_open("usage.db",&traffic));
    sql(traffic,"UPDATE usage_daily SET down=56 WHERE device=0");
    assert(pair_snapshot("backup",stamp,&h)!=OK && access("backup",F_OK));
    sql(traffic,"UPDATE usage_daily SET down=55 WHERE device=0");
    sql(db,"BEGIN IMMEDIATE; UPDATE customer SET name='pending'");
    assert(!pair_snapshot("backup",stamp,&h));
    sql(db,"ROLLBACK");
    assert(h.up==9007199254740993ULL && h.down==55);
    assert(pair_snapshot("backup",stamp,&h)!=OK);
    assert(pair_snapshot("../escape",stamp,&h)==BAD_INPUT);
    assert(pair_candidate(db,"work_private","new",stamp,&h)==BAD_INPUT);
    assert(!symlink("alias","backup/usage.db-wal"));
    assert(pair_candidate(db,"backup","new",stamp,&h)==BAD_INPUT && access("new",F_OK));
    assert(!unlink("backup/usage.db-wal"));
    int moved=0;
    sqlite3_progress_handler(db,1,move_registry,&moved);
    assert(pair_candidate(db,"backup","stale",stamp,&h)!=OK && access("stale",F_OK));
    sqlite3_progress_handler(db,0,NULL,NULL);
    assert(moved && !rename("backup/displaced","backup/ledger.db"));
    sql(db,"UPDATE customer SET name='later'");
    sql(traffic,"UPDATE usage_daily SET down=77");
    assert(!pair_candidate(db,"backup","new",stamp+3600,&h));
    sqlite3 *billing=reader("new/ledger.db"),*daily=reader("new/usage.db");
    assert(scalar(billing,"SELECT count(*) FROM customer WHERE name='History'")==1);
    assert(scalar(db,"SELECT count(*) FROM customer WHERE name='later'")==1);
    assert(scalar(daily,"SELECT down FROM usage_daily WHERE device=11")==55);
    assert(scalar(traffic,"SELECT down FROM usage_daily WHERE device=11")==77);
    assert(!scalar(daily,"SELECT count(*) FROM usage_cursor"));
    assert(!sqlite3_close(billing) && !sqlite3_close(daily));
    PairReview *review=NULL;
    PairImpact impact;
    assert(!pair_review("backup",stamp,&review,&impact));
    assert(impact.as_of_day==20261231 && impact.billing.customers.changed==1 &&
           impact.current.up==9007199254740993ULL && impact.current.down==77 &&
           impact.saved.down==55 && impact.devices.changed==1 && impact.accounts.changed==1);
    assert(!pair_recheck(review,stamp+1));
    assert(pair_recheck(review,stamp+100)==STALE); /* Dhaka midnight */
    assert(pair_recheck(review,stamp)==BAD_INPUT);
    pair_close(review);
    sqlite3 *saved_usage=NULL;
    assert(!sqlite3_open("backup/usage.db",&saved_usage));
    sql(saved_usage,"INSERT INTO usage_cursor VALUES(11,1,20261231,1,1,0,0)");
    assert(pair_review("backup",stamp,&review,&impact)==BAD_INPUT && !review);
    assert(pair_candidate(db,"backup","tainted",stamp,&h)!=OK && access("tainted",F_OK));
    sql(saved_usage,"DELETE FROM usage_cursor");
    assert(!pair_review("backup",stamp,&review,&impact));
    sql(saved_usage,"UPDATE usage_daily SET down=54");
    assert(pair_recheck(review,stamp)==STALE);
    pair_close(review);
    sql(saved_usage,"UPDATE usage_daily SET down=55");
    assert(!sqlite3_close(saved_usage));
    assert(!pair_review("backup",stamp,&review,&impact));
    sql(traffic,"UPDATE usage_daily SET down=78");
    assert(pair_recheck(review,stamp)==STALE);
    pair_close(review);
    assert(!pair_review("backup",stamp,&review,&impact));
    sql(db,"UPDATE customer SET name='another'");
    assert(pair_recheck(review,stamp)==STALE);
    pair_close(review);
    assert(!pair_review("backup",stamp,&review,&impact));
    assert(!rename("backup/usage.db","backup/moved"));
    assert(pair_recheck(review,stamp)==STALE);
    pair_close(review);
    assert(!rename("backup/moved","backup/usage.db"));
    sql(traffic,"INSERT INTO usage_daily VALUES(20261230,1,0,4,6),(20261230,1,11,4,6)");
    assert(!pair_review("backup",stamp,&review,&impact));
    assert(impact.accounts.removed==1 && impact.devices.removed==1 && impact.current.first==20261230);
    assert(pair_recheck(review,stamp-1)==STALE);
    pair_close(review);
    sql(traffic,"UPDATE usage_source SET stamp=stamp-300");
    assert(!pair_review("backup",stamp-300,&review,&impact));
    assert(!pair_recheck(review,stamp-181));
    assert(pair_recheck(review,stamp-180)==STALE);
    pair_close(review);
    assert(!sqlite3_close(db) && !sqlite3_close(traffic));
    sqlite3 *preview_db=reader("billing.db"),*history=reader("usage.db");
    assert(!history_preview(history,preview_db,stamp,ALL_TRAFFIC,NULL,0,&v));
    assert(v.affected.days_by_customer==2 && v.removed_days==2 && v.affected.device_rows==2 &&
           v.affected.first==20261230 && v.affected.last==20261231 && v.affected.down==84);
    sqlite3 *clean=fresh("clean-history");
    TrafficSelection wrong={11,2};
    assert(history_retain(history,preview_db,clean,stamp,SELECT_DEVICES,&wrong,1,&v)==SQLITE_NOTFOUND);
    assert(!history_retain(history,preview_db,clean,stamp,SELECT_DEVICES,&item,1,&v));
    assert(v.removed_days==2 && !v.adjusted_days && v.affected.down==84);
    assert(!scalar(clean,"SELECT count(*) FROM usage_daily"));
    assert(scalar(history,"SELECT count(*) FROM usage_daily")==4);
    assert(!sqlite3_close(clean));
    puts("PASS offline retained history over two dates, wrong owner, pending and inconsistent rows refused");
    assert(!sqlite3_close(history) && !sqlite3_close(preview_db));
    puts("PASS read-only traffic preview, multiple dates, pending and inconsistent totals");
    TrafficReview *scope=NULL;
    assert(traffic_review(SELECT_DEVICES,&wrong,1,stamp,&scope,&v)!=OK && !scope);
    assert(!traffic_review(ALL_TRAFFIC,NULL,0,stamp-300,&scope,&v));
    assert(traffic_stage(scope,stamp-180)==STALE && traffic_stage(scope,stamp-299)==BAD_INPUT);
    traffic_close(scope);
    assert(!traffic_review(SELECT_DEVICES,&item,1,stamp,&scope,&v));
    assert(traffic_stage(scope,stamp+100)==STALE);
    traffic_close(scope);
    assert(!traffic_review(SELECT_DEVICES,&item,1,stamp,&scope,&v));
    assert(traffic_stage(scope,stamp-1)==STALE);
    traffic_close(scope);
    assert(!traffic_review(SELECT_DEVICES,&item,1,stamp,&scope,&v));
    assert(!chmod("usage.db",0644) && !chmod("usage.db",0600));
    assert(traffic_stage(scope,stamp)==STALE);
    traffic_close(scope);
    assert(!traffic_review(SELECT_DEVICES,&item,1,stamp,&scope,&v));
    assert(!sqlite3_open("usage.db",&traffic));
    sql(traffic,"UPDATE usage_daily SET down=down+1 WHERE day=20261230");
    sql(traffic,"UPDATE usage_daily SET down=down-1 WHERE day=20261230");
    assert(!sqlite3_close(traffic));
    assert(traffic_stage(scope,stamp)==STALE);
    traffic_close(scope);
    assert(!traffic_review(SELECT_DEVICES,&item,1,stamp,&scope,&v));
    assert(!rename("billing.db","away") && !symlink("away","billing.db"));
    assert(traffic_stage(scope,stamp)==STALE);
    assert(!unlink("billing.db") && !rename("away","billing.db"));
    traffic_close(scope);
    assert(access("retained-pair",F_OK));
    puts("PASS offline scoped review rejects expiry, clock rollback, midnight, permission and generation changes");
    stage_loss(stamp);
    assert(!store_open("billing.db",false,&db) && !sqlite3_open("usage.db",&traffic));
    rehearse(db,traffic,stamp);
    sql(traffic,"UPDATE usage_daily SET down=0 WHERE device=0");
    assert(pair_review("backup",stamp,&review,&impact)!=OK && !review);
    assert(!sqlite3_close(db) && !sqlite3_close(traffic));
    puts("PASS paired impact, exact device-day differences, midnight and cross-store invalidation");
    puts("PASS paired private publication, rejected partial history and isolated recovery");
    puts("PASS independent daily history, owner and total reconciliation, interrupted copy and cold zero baseline");
}
