/* Deleting receipts and closing customers. Stop or fail the process at every
 * rename, removal, database write, sync and journal deletion. */
#define _GNU_SOURCE
#include "../policy/records.h"
#include "../policy/collection.h"
#include "../policy/rates.h"
#include "../backend/snapshot.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#define LIVE "billing.db"
#define TODAY 20260520
static int countdown=-1;
static int failing;  /* 0 stops, 1 fails from here on, 2 fails once. */
static bool hit(void)
{
    if (countdown>0) countdown--;
    if (countdown) return false;
    if (!failing) _exit(9);
    if (failing==2) countdown=-1;
    return true;
}
int __real_renameat2(int,const char *,int,const char *,unsigned);
int __real_unlink(const char *);
int __real_rmdir(const char *);
int __wrap_renameat2(int a,const char *x,int b,const char *y,unsigned f) { return hit() ? -1 : __real_renameat2(a,x,b,y,f); }
int __wrap_unlink(const char *x) { return hit() ? -1 : __real_unlink(x); }
int __wrap_rmdir(const char *x) { return hit() ? -1 : __real_rmdir(x); }

/* A thin layer over the default SQLite file system. */
typedef struct { sqlite3_io_methods m; const sqlite3_io_methods *real; } Methods;
static Methods tables[8];
static sqlite3_vfs shim,*base;
#define REAL(f) (((const Methods *)(const void *)(f)->pMethods)->real)
static int shim_write(sqlite3_file *f,const void *p,int n,sqlite3_int64 at)
{
    return hit() ? SQLITE_FULL : REAL(f)->xWrite(f,p,n,at);
}
static int shim_sync(sqlite3_file *f,int flags)
{
    return hit() ? SQLITE_IOERR_FSYNC : REAL(f)->xSync(f,flags);
}
static int shim_open(sqlite3_vfs *v,const char *name,sqlite3_file *f,int flags,int *out)
{
    (void)v;
    int rc=base->xOpen(base,name,f,flags,out);
    if (rc || !f->pMethods) return rc;
    int i=0;
    while (tables[i].real && tables[i].real!=f->pMethods) assert(++i<8);
    tables[i].real=f->pMethods;
    tables[i].m=*f->pMethods;
    tables[i].m.xWrite=shim_write;
    tables[i].m.xSync=shim_sync;
    f->pMethods=&tables[i].m;
    return SQLITE_OK;
}
static int shim_delete(sqlite3_vfs *v,const char *name,int sync)
{
    (void)v;
    return hit() ? SQLITE_IOERR_DELETE : base->xDelete(base,name,sync);
}

static Admin admin;
static Ticket ticket;
static RecordReview review;

/* The session clock never runs backwards, so each call starts afresh. */
static Admin *host(void)
{
    admin=(Admin){.live=ticket,.last=1,.expires=100000};
    return &admin;
}

static sqlite3 *load(const char *path)
{
    sqlite3 *db=NULL;
    assert(store_open(path,false,&db)==OK && !note_init(db)); /* As the writer opens it. */
    return db;
}

static int64_t scalar(sqlite3 *db,const char *sql)
{
    sqlite3_stmt *s=NULL;
    assert(!sqlite3_prepare_v2(db,sql,-1,&s,NULL) && sqlite3_step(s)==SQLITE_ROW);
    int64_t v=sqlite3_column_int64(s,0);
    assert(!sqlite3_finalize(s));
    return v;
}

/* Every row of every table that a deletion may touch. */
static char *dump(const char *path)
{
    sqlite3 *db=load(path);
    char *out=NULL;
    size_t size=0;
    FILE *f=open_memstream(&out,&size);
    const char *names[]={"ledger","customer","device","audit","payment_note","customer_rates"};
    for (int i=0;i<6;i++) {
        char sql[64];
        snprintf(sql,sizeof sql,"SELECT * FROM %s",names[i]);
        sqlite3_stmt *s=NULL;
        assert(!sqlite3_prepare_v2(db,sql,-1,&s,NULL));
        while (sqlite3_step(s)==SQLITE_ROW) {
            for (int k=0;k<sqlite3_column_count(s);k++) {
                const unsigned char *t=sqlite3_column_text(s,k);
                fprintf(f,"%s|",t ? (const char *)t : "-");
            }
            fputc('\n',f);
        }
        assert(!sqlite3_finalize(s));
    }
    assert(!fclose(f) && !sqlite3_close(db));
    return out;
}

static void enroll(sqlite3 *db,int id)
{
    ChangeSet c={.change=ENROLL,.customer=id,.request=1,.day=20260101,.name="Secret Name",
        .phone="0170",.cap=2,.plan={.fee=500,.end=20260131,.anchor=31,.grace=5}};
    assert(registry_change(db,&c)==OK);
    c=(ChangeSet){.change=ATTACH,.customer=id,.request=2,.expected=1,.day=20260101,.device=10+id,
        .mac=id==1 ? "02AB00000001" : id==2 ? "02AB00000002" : "02AB00000003"};
    assert(registry_change(db,&c)==OK);
}

static Entry act(sqlite3 *db,int id,int day,enum Operation op,int64_t amount)
{
    Entry old,e;
    assert(store_latest(db,id,&old)==OK);
    assert(store_apply(db,id,old.account.revision,old.account.last_request+1,day,op,amount,AUTO,&e)==OK);
    if (op!=UNDO) {
        char sql[128];
        snprintf(sql,sizeof sql,"INSERT INTO payment_note VALUES(%d,%d,2,'PRIVATE-%d-%d')",id,
            (int)e.account.revision,id,(int)e.account.revision);
        assert(!sqlite3_exec(db,sql,NULL,NULL,NULL));
    }
    return e;
}

static int confirm(sqlite3 *db,int64_t now,int *count)
{
    enum RecordKind kind;
    unsigned char token[16];
    memcpy(token,review.token,16);
    int rc=records_confirm(&review,host(),&ticket,db,LIVE,now,TODAY,token,&kind,count);
    /* A confirmation value works once, whatever happened. */
    assert(records_confirm(&review,host(),&ticket,db,LIVE,now,TODAY,token,&kind,count)==STALE);
    return rc;
}

static int pick(sqlite3 *db,const ReceiptKey *keys,int count)
{
    return records_pick(&review,host(),&ticket,db,LIVE,100,TODAY,keys,count);
}

static int until(sqlite3 *db,int owner,int day)
{
    return records_until(&review,host(),&ticket,db,LIVE,100,TODAY,owner,day);
}

static bool same(const Entry *a,const Entry *b)
{
    const Plan *p=&a->account.plan,*q=&b->account.plan;
    return a->op==b->op && a->amount==b->amount && a->base_revision==b->base_revision &&
        a->account.revision==b->account.revision && a->account.last_request==b->account.last_request &&
        a->account.last_day==b->account.last_day && p->end==q->end && p->credit==q->credit &&
        p->anchor==q->anchor && p->fee==q->fee && p->grace==q->grace && p->blocked==q->blocked && p->forced==q->forced;
}

static void rules(void)
{
    sqlite3 *db=load(LIVE);
    int count=0;
    const ReceiptImpact *v=&review.receipts;
    CollectionWalk walk={0};
    CollectionPage before,after;
    assert(!collection_read(db,host(),&ticket,100,TODAY,0,0,NULL,&walk,&before));
    /* The newest entry of an open account stays correctable. */
    assert(pick(db,(ReceiptKey[]){{2,1}},1)==OK && !v->count && v->kept==1 && !review.kind);
    assert(confirm(db,101,&count)==STALE);
    /* Unknown, reversal, opening and repeated entries are refused. */
    assert(pick(db,(ReceiptKey[]){{9,1}},1)==STALE && pick(db,(ReceiptKey[]){{1,5}},1)==STALE);
    assert(pick(db,(ReceiptKey[]){{1,0}},1)==BAD_INPUT && pick(db,(ReceiptKey[]){{1,1},{1,1}},2)==BAD_INPUT);
    assert(pick(db,(ReceiptKey[]){{1,1}},0)==BAD_INPUT && pick(db,(ReceiptKey[]){{1,1}},RECORDS_PICK+1)==BAD_INPUT);
    Ticket other=ticket;
    other.csrf[0]^=1;
    assert(records_until(&review,host(),&other,db,LIVE,100,TODAY,0,TODAY)==FORBIDDEN);
    assert(until(db,0,TODAY+1)==BAD_INPUT && until(db,-1,TODAY)==BAD_INPUT);
    /* A correction brings both versions that it replaced. */
    assert(pick(db,(ReceiptKey[]){{1,3}},1)==OK && v->count==3 && v->added==2 && v->reversed==2);
    assert(v->taka==700 && v->month==0 && v->first==20260110 && v->last==20260112 && v->customers==1);
    assert(review.copy.plan==COPY_ADD);
    /* A replaced version alone does not need its correction. */
    assert(pick(db,(ReceiptKey[]){{1,1}},1)==OK && v->count==1 && !v->added && v->reversed==1 && !v->taka);
    /* Another session, a wrong value, a late or next-day answer. */
    enum RecordKind kind;
    unsigned char token[16];
    memcpy(token,review.token,16);
    assert(records_confirm(&review,host(),&other,db,LIVE,101,TODAY,token,&kind,&count)==FORBIDDEN);
    token[0]^=1;
    assert(records_confirm(&review,host(),&ticket,db,LIVE,101,TODAY,token,&kind,&count)==STALE);
    assert(review.kind && confirm(db,160,&count)==STALE);
    assert(until(db,0,TODAY)==OK);
    memcpy(token,review.token,16);
    assert(records_confirm(&review,host(),&ticket,db,LIVE,101,TODAY+1,token,&kind,&count)==STALE);
    /* A new backup in between changes what would be replaced. */
    assert(until(db,0,TODAY)==OK && backup_create(db,LIVE)==OK && confirm(db,101,&count)==STALE);
    assert(until(db,3,TODAY)==OK && v->count==1 && v->kept==1 && review.copy.plan==COPY_CURRENT);
    assert(until(db,1,TODAY)==OK && v->count==4 && v->taka==1700 && v->kept==0);
    assert(until(db,0,TODAY)==OK && v->count==5 && v->taka==2200 && v->month==0 && v->kept==2 && v->customers==2);
    char *whole=dump(LIVE);
    Entry one,two,three,seen;
    assert(!store_latest(db,1,&one) && !store_latest(db,2,&two) && !store_latest(db,3,&three));
    assert(confirm(db,101,&count)==OK && count==5);
    /* Slot 1 already matched, so nothing rotated. */
    BackupInfo info[BACKUP_COUNT];
    backups_list(info);
    assert(info[0].saved && !info[1].saved);
    char *copy=dump("backup-1/ledger.db");
    assert(!strcmp(copy,whole));
    free(copy);
    /* The money, dates and revisions of every account are untouched. */
    assert(!store_latest(db,1,&seen) && same(&seen,&one));
    assert(!store_latest(db,2,&seen) && same(&seen,&two));
    assert(!store_latest(db,3,&seen) && same(&seen,&three));
    assert(scalar(db,"SELECT count(*) FROM ledger")==11 && scalar(db,"SELECT count(*) FROM payment_note")==2);
    assert(scalar(db,"SELECT count(*) FROM ledger WHERE op=4 AND basis=1 AND amount=0 AND months=0")==5);
    assert(scalar(db,"SELECT until_day FROM ledger WHERE id=1 AND rev=1")==20260228);
    assert(scalar(db,"SELECT count(*) FROM audit WHERE action=7 AND day=20260520")==2);
    assert(system("grep -q PRIVATE-1-1 backup-1/ledger.db && ! grep -q PRIVATE-1-1 billing.db")==0);
    walk=(CollectionWalk){0};
    assert(!collection_read(db,host(),&ticket,100,TODAY,0,0,NULL,&walk,&after) && after.count==2 &&
        after.credit==before.credit && after.due==before.due && after.collected==before.collected);
    /* Correction and reversal of what is left still work. */
    Entry e;
    assert(!store_preview(db,&two.account,TODAY,CORRECT,1000,AUTO,&e) && e.account.plan.end==20260719);
    e=act(db,3,TODAY,UNDO,0);
    assert(e.account.plan.end==20260228 && until(db,3,TODAY)==OK && v->count==1 && v->reversed==1 && !v->taka);
    /* A payment made after the review changes nothing that was reviewed. */
    act(db,2,TODAY,PAY,500);
    assert(review.copy.plan==COPY_ADD && confirm(db,101,&count)==OK && count==1);
    /* What stays behind is a valid store, backup and restore source. */
    assert(!ledger_check("backup-1") && backup_create(db,LIVE)==OK && !backup_check(1));
    assert(backup_restore(&db,LIVE,3)==OK);
    copy=dump(LIVE);
    assert(!strcmp(copy,whole));
    free(copy);
    free(whole);
    /* Three stored copies: the owner is told which one goes. */
    db=load(LIVE);
    assert(until(db,1,20260110)==OK && v->count==1);
    assert(review.copy.plan==COPY_REPLACE && review.copy.slots[2].saved>0);
    assert(!sqlite3_close(db));
}

static int shut(sqlite3 *db,sqlite3_int64 owner,sqlite3_int64 version)
{
    return records_close(&review,host(),&ticket,db,LIVE,100,TODAY,&(AccountKey){owner,version},1);
}

static void close_account(void)
{
    sqlite3 *db=load(LIVE);
    int count=0;
    const CloseImpact *v=&review.closing;
    assert(shut(db,2,1)==STALE);
    assert(shut(db,8,1)==MISSING);
    assert(shut(db,2,2)==OK);
    assert(v->devices==1 && v->receipts==1 && v->taka==700 && v->credit==200 && v->end==20260609);
    act(db,2,TODAY,PAY,500);
    assert(confirm(db,101,&count)==STALE);
    assert(shut(db,2,2)==OK && v->receipts==2);
    assert(confirm(db,101,&count)==OK && count==1);
    Profile p;
    assert(registry_profile(db,2,&p)==MISSING && scalar(db,"SELECT count(*) FROM ledger WHERE id=2")==3);
    assert(scalar(db,"SELECT count(*) FROM device WHERE owner=2 AND mac IS NOT NULL")==0);
    assert(scalar(db,"SELECT name='' AND phone='' FROM customer WHERE id=2")==1);
    assert(shut(db,2,3)==MISSING);
    /* No correction is possible any more, so the last receipt can go too. */
    assert(until(db,2,TODAY)==OK && review.receipts.count==2 && !review.receipts.kept);
    assert(confirm(db,101,&count)==OK && count==2 && !backup_check(1));
    assert(scalar(db,"SELECT max(id) FROM ledger WHERE id<3")==2);
    assert(backup_restore(&db,LIVE,1)==OK);
    db=load(LIVE);
    assert(scalar(db,"SELECT count(*) FROM payment_note WHERE id=2")==2 && !sqlite3_close(db));
}

static void limits(void)
{
    sqlite3 *db=load(LIVE);
    int count=0;
    for (int i=0;i<RECORDS_LIMIT;i++) act(db,1,TODAY,PAY,1);
    assert(until(db,1,TODAY)==OK && review.receipts.count==RECORDS_LIMIT+3 && review.receipts.kept==1 && !review.kind);
    assert(confirm(db,101,&count)==STALE);
    assert(until(db,1,20260301)==OK && review.receipts.count==4 && confirm(db,101,&count)==OK);
    assert(until(db,1,TODAY)==OK && review.receipts.count==499 && review.receipts.month==499);
    assert(confirm(db,101,&count)==OK && count==499);
    /* A long chain of corrections cannot be split, so it is refused whole. */
    for (int i=0;i<=RECORDS_LIMIT;i++) act(db,3,TODAY,i ? CORRECT : PAY,500+i);
    act(db,3,TODAY,PAY,500);
    int64_t last=scalar(db,"SELECT max(rev)-1 FROM ledger WHERE id=3");
    assert(pick(db,(ReceiptKey[]){{3,last}},1)==OK && review.receipts.count>RECORDS_LIMIT && !review.kind);
    assert(!sqlite3_close(db));
}

int main(int argc,char **argv)
{
    assert(argc==2 && !chdir(argv[1]));
    umask(0077);
    memset(&ticket,7,sizeof ticket);
    base=sqlite3_vfs_find(NULL);
    shim=*base;
    shim.zName="shim";
    shim.pNext=NULL;
    shim.xOpen=shim_open;
    shim.xDelete=shim_delete;
    assert(!sqlite3_vfs_register(&shim,1));
    assert(!mkdir("base",0700) && !chdir("base"));
    sqlite3 *db=NULL;
    assert(store_open(LIVE,true,&db)==OK && registry_upgrade(db)==OK && collection_index(db)==OK && rates_init(db)==OK);
    for (int id=1;id<4;id++) enroll(db,id);
    /* 1: payment corrected twice, another payment and its successor policy. */
    act(db,1,20260110,PAY,500);
    act(db,1,20260111,CORRECT,600);
    act(db,1,20260112,CORRECT,700);
    act(db,1,20260215,PAY,1000);
    assert(store_policy(db,1,4,5,20260301,false,false)==OK);
    act(db,2,20260510,PAY,700);
    act(db,3,20260201,PAY,500);
    act(db,3,20260511,PAY,500);
    assert(!sqlite3_close(db) && !chdir(".."));
    assert(system("cp -a base rules")==0 && !chdir("rules"));
    rules();
    assert(!chdir("..") && system("cp -a base closed")==0 && !chdir("closed"));
    close_account();
    assert(!chdir("..") && system("cp -a base limits")==0 && !chdir("limits"));
    limits();
    assert(!chdir("..") && !chdir("base"));
    /* Three older copies, each different from the live records. */
    for (int i=0;i<3;i++) {
        db=load(LIVE);
        assert(backup_create(db,LIVE)==OK);
        ChangeSet c={.change=EDIT,.customer=3,.request=3+i,.expected=2+i,.day=20260512,
            .name="Edited",.phone="",.cap=3+i};
        assert(registry_change(db,&c)==OK && !sqlite3_close(db));
    }
    char *old=dump(LIVE),*newest=dump("backup-1/ledger.db"),*oldest=dump("backup-3/ledger.db");
    assert(!chdir(".."));
    static const AccountKey pair[]={{1,2},{3,5}};
    int points=0,refused=0;
    for (int op=0;op<2;op++) for (int mode=0;mode<3;mode++) {
        int before=0,after=0,finished=0;
        for (int stop=1;!finished;stop++) {
            assert(stop<400);
            assert(system("rm -rf case && cp -a base case")==0 && !chdir("case"));
            pid_t pid=fork();
            if (!pid) {
                failing=mode;
                countdown=-1;
                /* Count only what the confirmation does. */
                sqlite3 *live=load(LIVE);
                int count=0;
                assert((op ? records_close(&review,host(),&ticket,live,LIVE,100,TODAY,pair,2) :
                    until(live,0,TODAY))==OK && review.copy.plan==COPY_REPLACE);
                countdown=stop;
                int rc=confirm(live,101,&count);
                _exit(rc==OK ? 0 : rc==EXISTS ? 7 : rc==DB_ERROR ? 5 : 1);
            }
            int status;
            assert(waitpid(pid,&status,0)==pid && WIFEXITED(status));
            int code=WEXITSTATUS(status);
            assert(mode ? !code || code==7 || code==5 : !code || code==9);
            assert(backups_settle());
            char *live=dump(LIVE),*first=dump("backup-1/ledger.db"),*third=dump("backup-3/ledger.db");
            bool untouched=!strcmp(live,old),saved=!strcmp(first,old);
            /* All or nothing, and never without the exact copy. */
            if (untouched) {
                before++;
                assert(code);
                assert(saved || (!strcmp(first,newest) && !strcmp(third,oldest)));
            } else {
                after++;
                db=load(LIVE);
                assert(saved && code!=7);
                if (op) assert(scalar(db,"SELECT count(*) FROM customer WHERE retired=1 AND id IN (1,3)")==2);
                else assert(scalar(db,"SELECT count(*) FROM ledger WHERE op=4 AND basis=1")==5 &&
                            scalar(db,"SELECT count(*) FROM payment_note")==2);
                assert(!sqlite3_close(db));
            }
            refused+=code==7;
            finished=!code;
            free(live);
            free(first);
            free(third);
            assert(!chdir(".."));
            points++;
        }
        assert(before>5 && after);
    }
    assert(refused>20);
    free(old);
    free(newest);
    free(oldest);
    printf("PASS receipt deletion and account closing across %d stopped or failed steps\n",points);
    return 0;
}
