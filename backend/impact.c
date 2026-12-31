#define _GNU_SOURCE
#include "impact.h"
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

struct LedgerReview {
    sqlite3 *db[2];
    sqlite3_int64 stamp[2];
    bool used,ready;
};

void ledger_review_close(LedgerReview *review)
{
    if (!review) return;
    for (int i=0;i<2;i++) if (review->db[i]) sqlite3_close(review->db[i]);
    free(review);
}

int ledger_review_open(const char *live,const char *candidate,LedgerReview **out)
{
    if (!out) return BAD_INPUT;
    *out=NULL;
    const char *path[]={live,candidate};
    struct stat st[2];
    LedgerReview *r=calloc(1,sizeof *r);
    if (!r) return DB_ERROR;
    for (int i=0;i<2;i++) {
        if (!path[i] || !*path[i] || !strncmp(path[i],"file:",5) ||
            lstat(path[i],st+i) || !S_ISREG(st[i].st_mode) || st[i].st_nlink!=1 ||
            st[i].st_uid!=geteuid() || (st[i].st_mode&0077) ||
            (i && st[0].st_dev==st[1].st_dev && st[0].st_ino==st[1].st_ino) ||
            sqlite3_open_v2(path[i],r->db+i,SQLITE_OPEN_READONLY|SQLITE_OPEN_NOFOLLOW,NULL) ||
            /* The customer portal can briefly hold the live store. */
            sqlite3_busy_timeout(r->db[i],2000) ||
            sqlite3_exec(r->db[i],"PRAGMA trusted_schema=OFF;PRAGMA query_only=ON",NULL,NULL,NULL)) {
            ledger_review_close(r);
            return BAD_INPUT;
        }
    }
    *out=r;
    return OK;
}

static int lock_pair(LedgerReview *r,bool verify)
{
    for (int i=0;i<2;i++) {
        sqlite3 *db=r->db[i];
        int moved=1;
        if (sqlite3_exec(db,"BEGIN;SELECT id FROM customer LIMIT 1",NULL,NULL,NULL) ||
            sqlite3_file_control(db,"main",SQLITE_FCNTL_HAS_MOVED,&moved) || moved) return STALE;
        sqlite3_stmt *s=NULL;
        if (sqlite3_prepare_v2(db,"SELECT data_version FROM pragma_data_version,"
            "pragma_application_id,pragma_user_version WHERE application_id=1262572358 AND user_version=2",
            -1,&s,NULL)) return DB_ERROR;
        sqlite3_int64 v=sqlite3_step(s)==SQLITE_ROW ? sqlite3_column_int64(s,0) : 0;
        if (sqlite3_finalize(s) || !v || (verify && v!=r->stamp[i])) return STALE;
        r->stamp[i]=v;
    }
    return OK;
}

static int release(LedgerReview *r,int rc)
{
    for (int i=0;i<2;i++)
        if (!sqlite3_get_autocommit(r->db[i]) &&
            sqlite3_exec(r->db[i],"ROLLBACK",NULL,NULL,NULL)) rc=DB_ERROR;
    if (rc) r->ready=false;
    return rc;
}

static int compare(sqlite3_stmt *a,sqlite3_stmt *b,int keys,int *order,bool *changed)
{
    int columns=sqlite3_column_count(a);
    if (columns!=sqlite3_column_count(b)) return BAD_INPUT;
    for (int k=0;k<columns;k++) {
        int t=sqlite3_column_type(a,k);
        if (k<keys && ((t!=SQLITE_INTEGER && t!=SQLITE_TEXT) || sqlite3_column_type(b,k)!=t))
            return BAD_INPUT;
        if (t!=sqlite3_column_type(b,k)) { *changed=true; continue; }
        if (t==SQLITE_INTEGER) {
            sqlite3_int64 x=sqlite3_column_int64(a,k),y=sqlite3_column_int64(b,k);
            if (x!=y && k<keys) { *order=x<y ? -1 : 1; return OK; }
            if (x!=y) *changed=true;
        } else if (t==SQLITE_TEXT) {
            const unsigned char *x=sqlite3_column_text(a,k),*y=sqlite3_column_text(b,k);
            if (!x || !y) return DB_ERROR;
            int n=sqlite3_column_bytes(a,k),m=sqlite3_column_bytes(b,k);
            int differ=memcmp(x,y,(size_t)(n<m ? n : m));
            if (!differ) differ=n-m;
            if (differ && k<keys) { *order=differ<0 ? -1 : 1; return OK; }
            if (differ) *changed=true;
        } else if (t!=SQLITE_NULL) return BAD_INPUT;
    }
    return OK;
}

/* A true "closed" column, 0 for none, makes a row count as absent. Restoring
 * an earlier copy then adds a deleted customer instead of only changing one. */
static int walk2(LedgerReview *r,const char *const sql[2],int keys,int closed,ImpactRows *rows,LedgerImpact *money)
{
    sqlite3_stmt *s[2]={0};
    int rc=DB_ERROR;
    for (int i=0;i<2;i++)
        if (sqlite3_prepare_v2(r->db[i],sql[i],-1,s+i,NULL)) goto done;
    int step[]={sqlite3_step(s[0]),sqlite3_step(s[1])};
    while (step[0]!=SQLITE_DONE || step[1]!=SQLITE_DONE) {
        for (int i=0;i<2;i++) if (step[i]!=SQLITE_ROW && step[i]!=SQLITE_DONE) goto done;
        int order=step[0]==SQLITE_DONE ? 1 : step[1]==SQLITE_DONE ? -1 : 0;
        bool changed=false;
        if (!order && compare(s[0],s[1],keys,&order,&changed)) goto done;
        bool now=order<=0 && !(closed && sqlite3_column_int(s[0],closed));
        bool then=order>=0 && !(closed && sqlite3_column_int(s[1],closed));
        if (now && !then) rows->removed++;
        else if (then && !now) rows->added++;
        else if (order || changed) rows->changed++;
        for (int i=0;i<2;i++) {
            if (i ? order<0 : order>0) continue;
            if (money) {
                uint64_t *total=i ? &money->candidate_taka : &money->current_taka;
                sqlite3_int64 amount=sqlite3_column_int64(s[i],2);
                if (amount<0 || UINT64_MAX-*total<(uint64_t)amount) goto done;
                *total+=(uint64_t)amount;
            }
            step[i]=sqlite3_step(s[i]);
        }
    }
    rc=OK;
done:
    for (int i=0;i<2;i++) if (sqlite3_finalize(s[i])) rc=DB_ERROR;
    return rc;
}

static int walk(LedgerReview *r,const char *sql,int keys,int closed,ImpactRows *rows,LedgerImpact *money)
{
    const char *const both[]={sql,sql};
    return walk2(r,both,keys,closed,rows,money);
}

/* The tables of "late" come with their first entry. Without it they are empty. */
static int optional(LedgerReview *r,const char *name,const char *sql,int keys,ImpactRows *rows,bool late)
{
    int present=0;
    const char *both[]={sql,sql};
    for (int i=0;i<2;i++) {
        sqlite3_stmt *s=NULL;
        if (sqlite3_prepare_v2(r->db[i],"SELECT 1 FROM sqlite_schema WHERE type='table' AND name=?",
                              -1,&s,NULL)) return DB_ERROR;
        int step=sqlite3_bind_text(s,1,name,-1,SQLITE_STATIC) ? -1 : sqlite3_step(s);
        if (sqlite3_finalize(s) || (step!=SQLITE_ROW && step!=SQLITE_DONE)) return DB_ERROR;
        if (step==SQLITE_ROW) present++;
        else both[i]="SELECT 0 WHERE 0";
    }
    if (present==1 && !late) return BAD_INPUT;
    return present ? walk2(r,both,keys,0,rows,NULL) : OK;
}

int ledger_review_read(LedgerReview *r,LedgerImpact *out)
{
    if (!r || !out || r->used) return BAD_INPUT;
    r->used=true;
    LedgerImpact v={0};
    int rc=lock_pair(r,false);
    if (!rc) rc=walk(r,"SELECT id,retired,* FROM customer ORDER BY id",1,1,&v.customers,NULL);
    if (!rc) rc=walk(r,"SELECT * FROM device ORDER BY id",1,0,&v.devices,NULL);
    if (!rc) rc=walk(r,"SELECT * FROM ledger ORDER BY id,rev",2,0,&v.ledger,NULL);
    if (!rc) rc=walk(r,"SELECT * FROM audit ORDER BY owner,version",2,0,&v.audit,NULL);
    if (!rc) rc=optional(r,"payment_note","SELECT * FROM payment_note ORDER BY id,rev",2,&v.notes,false);
    if (!rc) rc=optional(r,"customer_rates","SELECT * FROM customer_rates ORDER BY owner,rev",2,&v.rates,false);
    if (!rc) rc=optional(r,"portal_settings","SELECT * FROM portal_settings ORDER BY id",1,&v.settings,false);
    if (!rc) rc=optional(r,"portal_ack","SELECT * FROM portal_ack ORDER BY owner,paid_through",2,&v.ack,false);
    if (!rc) rc=optional(r,"journal","SELECT * FROM journal ORDER BY seq",1,&v.notes,true);
    if (!rc) rc=optional(r,"receipt_edit","SELECT * FROM receipt_edit ORDER BY seq",1,&v.notes,true);
    if (!rc) rc=optional(r,"customer_card","SELECT * FROM customer_card ORDER BY seq",1,&v.notes,true);
    if (!rc) rc=optional(r,"tariff","SELECT * FROM tariff ORDER BY seq",1,&v.settings,true);
    if (!rc) rc=optional(r,"plan_batch","SELECT * FROM plan_batch ORDER BY batch,owner",2,&v.settings,true);
    if (!rc) rc=optional(r,"device_label","SELECT * FROM device_label ORDER BY mac",1,&v.settings,true);
    if (!rc) rc=walk(r,"SELECT p.id,p.rev,p.amount,p.day FROM ledger p WHERE p.op IN (1,2) "
                      "AND NOT EXISTS(SELECT 1 FROM ledger n WHERE n.id=p.id AND n.rev=p.rev+1 "
                      "AND n.op IN (2,3)) ORDER BY p.id,p.rev",2,0,&v.receipts,&v);
    rc=release(r,rc);
    if (!rc) {
        *out=v;
        r->ready=true;
    }
    return rc;
}

int ledger_review_check(LedgerReview *r)
{
    if (!r || !r->ready) return BAD_INPUT;
    return release(r,lock_pair(r,true));
}
