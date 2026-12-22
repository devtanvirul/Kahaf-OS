#define _GNU_SOURCE
#include "pair.h"
#include "scheduler.h"
#include "usage_store.h"
#include "../backend/snapshot.h"
#include <errno.h>
#include <stdlib.h>
#include <time.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/resource.h>
#include <unistd.h>

static bool private_item(const char *path,bool directory)
{
    struct stat st;
    return !lstat(path,&st) && st.st_uid==geteuid() && !(st.st_mode&0077) &&
        (directory ? S_ISDIR(st.st_mode) : S_ISREG(st.st_mode) && st.st_nlink==1);
}

static bool valid_name(const char *name)
{
    return name && *name && strncmp(name,"work_",5) && strlen(name)<=48 &&
        strspn(name,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")==strlen(name);
}

static bool reader(const char *path,sqlite3 **db)
{
    return private_item(path,false) &&
        !sqlite3_open_v2(path,db,SQLITE_OPEN_READONLY|SQLITE_OPEN_NOFOLLOW,NULL) &&
        !sqlite3_exec(*db,"PRAGMA trusted_schema=OFF;PRAGMA query_only=ON",NULL,NULL,NULL);
}

static bool standalone(const char *path)
{
    const char *suffix[]={"-journal","-wal","-shm"};
    for (int i=0;i<3;i++) {
        char file[96];
        struct stat st;
        snprintf(file,sizeof file,"%s%s",path,suffix[i]);
        if (!lstat(file,&st) || errno!=ENOENT) return false;
    }
    return true;
}

/* Account for two database copies, one full-size journal and space for
 * directory and schema writes. This is a conservative admission estimate,
 * never a reservation. A later write or sync error remains fatal. */
int pair_space(uint64_t billing,uint64_t usage,uint64_t block,uint64_t available,
               uint64_t file_limit,PairSpace *out)
{
    if (!out || !billing || !usage || !block) return BAD_INPUT;
    uint64_t largest=billing>usage ? billing : usage;
    uint64_t bytes[]={billing,usage,largest,65536};
    uint64_t need=0;
    for (size_t i=0;i<4;i++) {
        uint64_t blocks=bytes[i]/block+(bytes[i]%block!=0);
        if (blocks>UINT64_MAX-need) return RANGE_ERROR;
        need+=blocks;
    }
    if (need>UINT64_MAX/block || available>UINT64_MAX/block) return RANGE_ERROR;
    *out=(PairSpace){need*block,available*block,largest};
    return need<=available && largest<=file_limit ? OK : RANGE_ERROR;
}

int pair_preflight(const char *saved,const char *name,PairSpace *out)
{
    if (!out || !valid_name(name) || !private_item(".",true) ||
        (saved && (!valid_name(saved) || !private_item(saved,true)))) return BAD_INPUT;
    char ledger[80]="billing.db",daily[80]="usage.db";
    if (saved) {
        snprintf(ledger,sizeof ledger,"%s/ledger.db",saved);
        snprintf(daily,sizeof daily,"%s/usage.db",saved);
        if (!standalone(ledger) || !standalone(daily)) return BAD_INPUT;
    }
    struct stat a,b,target,root;
    if (!private_item(ledger,false) || !private_item(daily,false) ||
        lstat(ledger,&a) || lstat(daily,&b) || a.st_size<=0 || b.st_size<=0 ||
        lstat(".",&root) || (root.st_mode&0700)!=0700 ||
        faccessat(AT_FDCWD,".",W_OK|X_OK,AT_EACCESS)) return BAD_INPUT;
    if (!lstat(name,&target)) return EXISTS;
    if (errno!=ENOENT) return DB_ERROR;
    struct statvfs fs;
    struct rlimit limit;
    if (statvfs(".",&fs) || (fs.f_flag&ST_RDONLY) || getrlimit(RLIMIT_FSIZE,&limit))
        return DB_ERROR;
    if (fs.f_files && fs.f_favail<4) return RANGE_ERROR;
    return pair_space((uint64_t)a.st_size,(uint64_t)b.st_size,fs.f_frsize,fs.f_bavail,
                      limit.rlim_cur==RLIM_INFINITY ? UINT64_MAX : limit.rlim_cur,out);
}

static bool history_only(sqlite3 *db)
{
    sqlite3_stmt *q=NULL;
    if (sqlite3_prepare_v2(db,"SELECT 1 WHERE NOT EXISTS(SELECT 1 FROM usage_cursor) AND "
        "NOT EXISTS(SELECT 1 FROM usage_pending) AND NOT EXISTS(SELECT 1 FROM usage_source) "
        "AND NOT EXISTS(SELECT 1 FROM usage_retired)",-1,&q,NULL)) return false;
    bool ok=sqlite3_step(q)==SQLITE_ROW;
    return !sqlite3_finalize(q) && ok;
}

static bool synced(const char *path)
{
    int fd=open(path,O_RDONLY|O_CLOEXEC|O_NOFOLLOW);
    if (fd<0) return false;
    int rc=fsync(fd);
    return !close(fd) && !rc;
}

static bool fixed(sqlite3 *db)
{
    int moved=1;
    return !sqlite3_file_control(db,"main",SQLITE_FCNTL_HAS_MOVED,&moved) && !moved;
}

static bool intact(PairReview *r);

#ifdef PAIR_OFFLINE_LAB
struct TrafficReview {
    sqlite3 *db[2];
    struct stat stamp[2];
    sqlite3_int64 version[2],opened;
    bool used;
    TrafficImpact impact;
    enum TrafficScope scope;
    size_t count;
    TrafficSelection rows[];
};

static const char *const paths[]={"billing.db","usage.db"};

static bool same_files(TrafficReview *r)
{
    if (!private_item(".",true)) return false;
    for (int i=0;i<2;i++) {
        struct stat s,*before=&r->stamp[i];
        if (!private_item(paths[i],false) || !standalone(paths[i]) ||
            !fixed(r->db[i]) || lstat(paths[i],&s) ||
            before->st_dev!=s.st_dev || before->st_ino!=s.st_ino ||
            before->st_ctim.tv_sec!=s.st_ctim.tv_sec ||
            before->st_ctim.tv_nsec!=s.st_ctim.tv_nsec) return false;
    }
    return true;
}

static bool same_impact(const TrafficImpact *a,const TrafficImpact *b)
{
    const HistorySummary *x=&a->affected,*y=&b->affected;
    return x->days_by_customer==y->days_by_customer && x->device_rows==y->device_rows &&
        x->up==y->up && x->down==y->down && x->first==y->first && x->last==y->last &&
        a->removed_days==b->removed_days && a->adjusted_days==b->adjusted_days &&
        a->remaining_up==b->remaining_up && a->remaining_down==b->remaining_down &&
        a->as_of_day==b->as_of_day;
}
#endif

/* Lock the registry before copying it. DELETE journal readers prevent a
 * writer from committing a replacement until the usage snapshot finishes.
 * The copied registry supplies the actual ownership lookups. */
static int build(TrafficReview *filter,PairReview *review,sqlite3 *reference,const char *saved,const char *name,
                 sqlite3_int64 now,HistorySummary *out)
{
    if (!valid_name(name) || !out || !private_item(".",true) ||
        (saved && (!valid_name(saved) || !private_item(saved,true) || !reference)))
        return BAD_INPUT;
    char billing[80]="billing.db",usage[80]="usage.db";
    if (saved) {
        snprintf(billing,sizeof billing,"%s/ledger.db",saved);
        snprintf(usage,sizeof usage,"%s/usage.db",saved);
        if (!standalone(usage) || !standalone(billing)) return BAD_INPUT;
    }
    PairSpace space;
    int capacity=pair_preflight(saved,name,&space);
    if (capacity) return capacity;
    unsigned char nonce[12];
    sqlite3_randomness(sizeof nonce,nonce);
    char stage[32]="work_";
    for (int i=0;i<12;i++) snprintf(stage+5+2*i,3,"%02x",nonce[i]);
    char ledger[64],daily[64],journal[80];
    snprintf(ledger,sizeof ledger,"%s/ledger.db",stage);
    snprintf(daily,sizeof daily,"%s/usage.db",stage);
    snprintf(journal,sizeof journal,"%s-journal",daily);
    sqlite3 *guard=NULL,*source=NULL,*records=NULL,*copy=NULL,*dest=NULL;
    sqlite3_stmt *hold=NULL;
    bool created=false;
    int rc=DB_ERROR;
    HistorySummary summary={0};
    if (!reader(billing,&guard) || !reader(usage,&records) ||
        sqlite3_exec(guard,"BEGIN; SELECT id FROM customer LIMIT 1",NULL,NULL,NULL) ||
        sqlite3_prepare_v2(guard,"SELECT 1 FROM pragma_user_version WHERE user_version=2 AND "
            "(SELECT journal_mode FROM pragma_journal_mode)='delete'",-1,&hold,NULL) ||
        sqlite3_step(hold)!=SQLITE_ROW) goto done;
    if (saved && !history_only(records)) goto done;
    if (!saved && !reader(billing,&source)) goto done;
    if (saved ? ledger_recover(reference,saved,stage) : ledger_snapshot(source,stage)) goto done;
    created=true;
    int fd=open(daily,O_RDWR|O_CREAT|O_EXCL|O_CLOEXEC|O_NOFOLLOW,0600);
    if (fd<0 || close(fd) || !reader(ledger,&copy) ||
        sqlite3_open_v2(daily,&dest,SQLITE_OPEN_READWRITE|SQLITE_OPEN_NOFOLLOW,NULL) ||
        schedule_init(dest) || !usage_upgrade(dest)) goto done;
#ifdef PAIR_OFFLINE_LAB
    if (filter) {
        TrafficImpact actual;
        if (history_retain(records,copy,dest,now,filter->scope,
                           filter->count ? filter->rows : NULL,filter->count,&actual) ||
            !same_impact(&actual,&filter->impact)) goto done;
        summary=actual.affected;
    }
#else
    if (filter) goto done;
#endif
    if (!filter && history_copy(records,copy,dest,now,&summary)) goto done;
    if (sqlite3_close(dest)) goto done;
    dest=NULL;
    if (sqlite3_close(copy)) goto done;
    copy=NULL;
    if (!fixed(guard) || !fixed(records) || !synced(daily) || !synced(stage) ||
        (review && !intact(review)) ||
#ifdef PAIR_OFFLINE_LAB
        (filter && !same_files(filter)) ||
#endif
        renameat2(AT_FDCWD,stage,AT_FDCWD,name,RENAME_NOREPLACE)) goto done;
    created=false;
    if (synced(".")) {
        *out=summary;
        rc=OK;
    }
done:
    if (dest) sqlite3_close(dest);
    if (copy) sqlite3_close(copy);
    if (records) sqlite3_close(records);
    if (source) sqlite3_close(source);
    sqlite3_finalize(hold);
    if (guard) sqlite3_close(guard);
    if (created) {
        unlink(journal);
        unlink(daily);
        unlink(ledger);
        rmdir(stage);
    }
    return rc;
}

int pair_snapshot(const char *name,sqlite3_int64 now,HistorySummary *out)
{
    return build(NULL,NULL,NULL,NULL,name,now,out);
}

int pair_candidate(sqlite3 *reference,const char *name,const char *candidate,
                   sqlite3_int64 now,HistorySummary *out)
{
    if (!name) return BAD_INPUT;
    return build(NULL,NULL,reference,name,candidate,now,out);
}

struct PairReview {
    sqlite3 *file[4];
    char directory[49],path[4][80];
    sqlite3_int64 version[4],stamp,last;
    LedgerReview *billing;
    bool valid;
};

void pair_close(PairReview *r)
{
    if (!r) return;
    ledger_review_close(r->billing);
    for (int i=0;i<4;i++) if (r->file[i]) sqlite3_close(r->file[i]);
    free(r);
}

static int dhaka(sqlite3_int64 now)
{
    if (now<1577836800 || now>=4102444800LL) return 0;
    time_t local=now+21600;
    struct tm t;
    if (!gmtime_r(&local,&t)) return 0;
    return (t.tm_year+1900)*10000+(t.tm_mon+1)*100+t.tm_mday;
}

/* Acquire both ledgers before both traffic stores. No locks across
 * owner think time. data_version is compared only on the same handle. */
static bool intact(PairReview *r)
{
    if (!private_item(".",true) || !private_item(r->directory,true) ||
        !standalone(r->path[1]) || !standalone(r->path[3])) return false;
    for (int i=0;i<4;i++)
        if (!private_item(r->path[i],false) || !fixed(r->file[i])) return false;
    return true;
}

static int pin(PairReview *r,bool verify)
{
    if (!intact(r)) return STALE;
    for (int i=0;i<4;i++) {
        sqlite3 *db=r->file[i];
        sqlite3_stmt *q=NULL;
        const char *query=i<2 ? "BEGIN; SELECT id FROM customer LIMIT 1" :
            "BEGIN; SELECT day FROM usage_daily LIMIT 1";
        if (sqlite3_exec(db,query,NULL,NULL,NULL) || !fixed(db) ||
            sqlite3_prepare_v2(db,"PRAGMA data_version",-1,&q,NULL)) return STALE;
        sqlite3_int64 v=sqlite3_step(q)==SQLITE_ROW ? sqlite3_column_int64(q,0) : 0;
        if (sqlite3_finalize(q) || !v || (verify && v!=r->version[i])) return STALE;
        r->version[i]=v;
    }
    return OK;
}

static int unpin(PairReview *r,int rc)
{
    for (int i=3;i>=0;i--) {
        sqlite3 *db=r->file[i];
        if (db && !sqlite3_get_autocommit(db) && sqlite3_exec(db,"ROLLBACK",NULL,NULL,NULL))
            rc=DB_ERROR;
    }
    r->valid=!rc;
    return rc;
}

static int differences(sqlite3 *left,sqlite3 *right,PairImpact *v)
{
    sqlite3_stmt *a=NULL,*b=NULL;
    const char *sql="SELECT day,customer,device,up,down FROM usage_daily ORDER BY day,customer,device";
    int rc=DB_ERROR;
    if (sqlite3_prepare_v2(left,sql,-1,&a,NULL) || sqlite3_prepare_v2(right,sql,-1,&b,NULL)) goto done;
    int x=sqlite3_step(a),y=sqlite3_step(b);
    while (x!=SQLITE_DONE || y!=SQLITE_DONE) {
        if ((x!=SQLITE_ROW && x!=SQLITE_DONE) || (y!=SQLITE_ROW && y!=SQLITE_DONE)) goto done;
        int order=x==SQLITE_DONE ? 1 : y==SQLITE_DONE ? -1 : 0;
        for (int k=0;k<3 && !order;k++) {
            sqlite3_int64 l=sqlite3_column_int64(a,k),r=sqlite3_column_int64(b,k);
            order=(l>r)-(l<r);
        }
        ImpactRows *rows=sqlite3_column_int64(order>0 ? b : a,2) ? &v->devices : &v->accounts;
        if (order<0) rows->removed++;
        else if (order>0) rows->added++;
        else if (sqlite3_column_int64(a,3)!=sqlite3_column_int64(b,3) ||
                 sqlite3_column_int64(a,4)!=sqlite3_column_int64(b,4)) rows->changed++;
        if (order<=0) x=sqlite3_step(a);
        if (order>=0) y=sqlite3_step(b);
    }
    rc=OK;
done:
    if (sqlite3_finalize(a)) rc=DB_ERROR;
    if (sqlite3_finalize(b)) rc=DB_ERROR;
    return rc;
}

int pair_review(const char *name,sqlite3_int64 now,PairReview **review,PairImpact *out)
{
    if (!review) return BAD_INPUT;
    *review=NULL;
    PairImpact v={.as_of_day=dhaka(now)};
    if (!out || !v.as_of_day || !valid_name(name) || !private_item(".",true) ||
        !private_item(name,true)) return BAD_INPUT;
    char ledger[80],daily[80];
    snprintf(ledger,sizeof ledger,"%s/ledger.db",name);
    snprintf(daily,sizeof daily,"%s/usage.db",name);
    if (!standalone(ledger) || !standalone(daily)) return BAD_INPUT;
    const char *path[]={"billing.db",ledger,"usage.db",daily};
    PairReview *r=calloc(1,sizeof *r);
    if (!r) return DB_ERROR;
    int rc=OK;
    for (int i=0;i<4;i++) {
        strcpy(r->path[i],path[i]);
        if (!reader(path[i],r->file+i)) { rc=BAD_INPUT; break; }
    }
    strcpy(r->directory,name);
    if (!rc) rc=pin(r,false);
    if (!rc && !history_only(r->file[3])) rc=BAD_INPUT;
    if (!rc) rc=ledger_review_open(path[0],path[1],&r->billing);
    if (!rc) rc=ledger_review_read(r->billing,&v.billing);
    if (!rc && (history_inspect(r->file[2],r->file[0],now,&v.current) ||
                history_inspect(r->file[3],r->file[1],now,&v.saved))) rc=BAD_INPUT;
    if (!rc) rc=differences(r->file[2],r->file[3],&v);
    rc=unpin(r,rc);
    if (rc) { pair_close(r); return rc; }
    r->stamp=r->last=now;
    *out=v;
    *review=r;
    return OK;
}

static int validate_review(PairReview *r,sqlite3_int64 now)
{
    if (!r || !r->valid) return BAD_INPUT;
    if (now<r->last || now-r->stamp>=120 || dhaka(now)!=dhaka(r->stamp))
        return STALE;
    r->last=now;
    int rc=pin(r,true);
    if (!rc) rc=ledger_review_check(r->billing);
    return rc;
}

int pair_recheck(PairReview *r,sqlite3_int64 now)
{
    if (!r || !r->valid) return BAD_INPUT;
    int rc=validate_review(r,now);
    return unpin(r,rc);
}

#ifdef PAIR_OFFLINE_LAB
void traffic_close(TrafficReview *r)
{
    if (!r) return;
    for (int i=0;i<2;i++) if (r->db[i]) sqlite3_close(r->db[i]);
    free(r);
}

static bool lock_traffic(TrafficReview *r,bool verify)
{
    for (int i=0;i<2;i++) {
        sqlite3 *db=r->db[i];
        sqlite3_stmt *q=NULL;
        if (sqlite3_exec(db,i ? "BEGIN; SELECT day FROM usage_daily LIMIT 1" :
                                "BEGIN; SELECT id FROM customer LIMIT 1",NULL,NULL,NULL) ||
            sqlite3_prepare_v2(db,"PRAGMA data_version",-1,&q,NULL)) return false;
        sqlite3_int64 v=sqlite3_step(q)==SQLITE_ROW ? sqlite3_column_int64(q,0) : 0;
        if (sqlite3_finalize(q) || !v || (verify && v!=r->version[i])) return false;
        r->version[i]=v;
    }
    return same_files(r);
}

static int unlock_traffic(TrafficReview *r,int rc)
{
    for (int i=1;i>=0;i--)
        if (!sqlite3_get_autocommit(r->db[i]) &&
            sqlite3_exec(r->db[i],"ROLLBACK",NULL,NULL,NULL)) rc=DB_ERROR;
    return rc;
}

int traffic_review(enum TrafficScope scope,const TrafficSelection *rows,size_t count,
                   sqlite3_int64 now,TrafficReview **review,TrafficImpact *out)
{
    if (!review) return BAD_INPUT;
    *review=NULL;
    if (!out || !dhaka(now) || !private_item(".",true) ||
        (scope==ALL_TRAFFIC ? (rows || count) :
         (scope!=SELECT_DEVICES || !rows || !count || count>256))) return BAD_INPUT;
    TrafficReview *r=calloc(1,sizeof *r+count*sizeof *rows);
    if (!r) return DB_ERROR;
    r->scope=scope;
    r->count=count;
    r->opened=now;
    if (count) memcpy(r->rows,rows,count*sizeof *rows);
    for (int i=0;i<2;i++) {
        if (!standalone(paths[i]) || lstat(paths[i],&r->stamp[i]) ||
            !reader(paths[i],&r->db[i])) { traffic_close(r); return BAD_INPUT; }
    }
    /* Pin the same two generations while the preview uses its own transactions. */
    sqlite3 *billing=NULL,*usage=NULL;
    int rc=BAD_INPUT;
    if (lock_traffic(r,false) && reader(paths[0],&billing) && reader(paths[1],&usage) &&
        !history_preview(usage,billing,now,scope,count ? r->rows : NULL,count,&r->impact) &&
        fixed(billing) && fixed(usage) && same_files(r)) rc=OK;
    if (billing && sqlite3_close(billing)) rc=DB_ERROR;
    if (usage && sqlite3_close(usage)) rc=DB_ERROR;
    rc=unlock_traffic(r,rc);
    if (rc) { traffic_close(r); return rc; }
    *out=r->impact;
    *review=r;
    return OK;
}

int traffic_stage(TrafficReview *r,sqlite3_int64 now)
{
    if (!r || r->used) return BAD_INPUT;
    r->used=true;
    if (now<r->opened || now-r->opened>=120 || dhaka(now)!=r->impact.as_of_day)
        return STALE;
    HistorySummary affected;
    int rc=lock_traffic(r,true) ?
        build(r,NULL,NULL,NULL,"retained-pair",now,&affected) : STALE;
    return unlock_traffic(r,rc);
}

/* No activation. Never take a new source or destination name from a client.
 * Retain all four review locks through the no-replace directory rename. */
int pair_rehearse(PairReview *r,sqlite3_int64 now,HistorySummary *out)
{
    if (!r || !r->valid || !out) return BAD_INPUT;
    HistorySummary h={0};
    sqlite3 *reference=NULL;
    int rc=validate_review(r,now);
    if (!rc && !reader(r->path[0],&reference)) rc=DB_ERROR;
    if (!rc) rc=build(NULL,r,reference,r->directory,"rehearsal",now,&h);
    if (reference && sqlite3_close(reference)) rc=DB_ERROR;
    rc=unpin(r,rc);
    r->valid=false;
    if (!rc) *out=h;
    return rc;
}
#endif
