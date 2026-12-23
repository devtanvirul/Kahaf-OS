#define _GNU_SOURCE
#include "cleanup.h"
#include <openssl/crypto.h>
#include <openssl/rand.h>
#include <string.h>
#include <time.h>

void cleanup_clear(CleanupReview *review) { OPENSSL_cleanse(review,sizeof *review); }

int cleanup_latest(int today)
{
    struct tm t={.tm_year=today/10000-1900,.tm_mon=today/100%100-1,.tm_mday=today%100-2,.tm_hour=12};
    if (today<20000101 || today>99991231 || timegm(&t)<0) return 0;
    return (t.tm_year+1900)*10000+(t.tm_mon+1)*100+t.tm_mday;
}

/* Device zero is the total of an account. */
static int measure(sqlite3 *db,sqlite3_int64 owner,int until,CleanupImpact *out)
{
    sqlite3_stmt *q=NULL;
    int rc=sqlite3_prepare_v2(db,"SELECT count(DISTINCT day),count(DISTINCT customer),coalesce(min(day),0),"
        "coalesce(max(day),0),count(*),coalesce(sum(up) FILTER (WHERE device=0),0),"
        "coalesce(sum(down) FILTER (WHERE device=0),0) FROM usage_daily WHERE day<=?1 AND (?2=0 OR customer=?2)",
        -1,&q,NULL) || sqlite3_bind_int(q,1,until) || sqlite3_bind_int64(q,2,owner) ||
        sqlite3_step(q)!=SQLITE_ROW ? DB_ERROR : OK;
    if (!rc) *out=(CleanupImpact){sqlite3_column_int(q,0),sqlite3_column_int(q,1),sqlite3_column_int(q,2),
        sqlite3_column_int(q,3),sqlite3_column_int64(q,4),sqlite3_column_int64(q,5),sqlite3_column_int64(q,6)};
    return sqlite3_finalize(q) ? DB_ERROR : rc;
}

static bool same(const CleanupImpact *a,const CleanupImpact *b)
{
    return a->days==b->days && a->customers==b->customers && a->first==b->first && a->last==b->last &&
        a->rows==b->rows && a->up==b->up && a->down==b->down;
}

int cleanup_review(CleanupReview *r,Admin *admin,const Ticket *ticket,sqlite3 *usage,
                   int64_t now,int today,sqlite3_int64 owner,int until)
{
    if (!r) return BAD_INPUT;
    if (!admin_authorized(admin,ticket,now)) return FORBIDDEN;
    cleanup_clear(r);
    if (!usage) return MISSING;
    if (owner<0 || until<20000101 || until>cleanup_latest(today)) return BAD_INPUT;
    if (now>INT64_MAX-60) return RANGE_ERROR;
    int rc=measure(usage,owner,until,&r->impact);
    if (rc || !r->impact.rows || r->impact.rows>CLEANUP_ROWS) return rc;
    if (RAND_bytes(r->token,sizeof r->token)!=1) { cleanup_clear(r); return AUTH_ERROR; }
    r->ticket=*ticket;
    r->deadline=now+60;
    r->owner=owner;
    r->until=until;
    r->ready=true;
    return OK;
}

static int erase(sqlite3 *db,const CleanupReview *r)
{
    /* A gap belongs to a device. Keep it while another customer had the
     * device on that day. */
    static const char *const sql[]={
        "DELETE FROM hours.hour WHERE day<=?1 AND ((?2=0 AND customer>=0) OR customer=?2)",
        "DELETE FROM usage_gap WHERE day<=?1 AND (?2=0 OR (EXISTS(SELECT 1 FROM usage_daily d "
            "WHERE d.day=usage_gap.day AND d.customer=?2 AND d.device=usage_gap.device) AND "
            "NOT EXISTS(SELECT 1 FROM usage_daily d WHERE d.day=usage_gap.day AND d.customer<>?2 "
            "AND d.device=usage_gap.device)))",
        "DELETE FROM usage_daily WHERE day<=?1 AND (?2=0 OR customer=?2)"};
    for (int i=sqlite3_db_filename(db,"hours") ? 0 : 1;i<3;i++) {
        sqlite3_stmt *q=NULL;
        bool ok=!sqlite3_prepare_v2(db,sql[i],-1,&q,NULL) && !sqlite3_bind_int(q,1,r->until) &&
            !sqlite3_bind_int64(q,2,r->owner) && sqlite3_step(q)==SQLITE_DONE;
        if (sqlite3_finalize(q) || !ok) return DB_ERROR;
    }
    return sqlite3_changes(db)==r->impact.rows ? OK : DB_ERROR;
}

int cleanup_confirm(CleanupReview *r,Admin *admin,const Ticket *ticket,sqlite3 *usage,
                    int64_t now,const unsigned char token[16],int *days)
{
    CleanupImpact found;
    if (!r || !token || !days) return BAD_INPUT;
    if (!admin_authorized(admin,ticket,now)) return FORBIDDEN;
    if (!r->ready || CRYPTO_memcmp(token,r->token,16) || CRYPTO_memcmp(&r->ticket,ticket,sizeof *ticket)) return STALE;
    int rc=now<r->deadline && usage ? OK : STALE;
    if (!rc && sqlite3_exec(usage,"PRAGMA synchronous=FULL;PRAGMA secure_delete=ON;BEGIN IMMEDIATE",NULL,NULL,NULL))
        rc=EXISTS;
    if (!rc) {
        rc=measure(usage,r->owner,r->until,&found);
        if (!rc && !same(&found,&r->impact)) rc=STALE;
        if (!rc) rc=erase(usage,r);
        if (!rc && sqlite3_exec(usage,"COMMIT",NULL,NULL,NULL)) rc=DB_ERROR;
        if (rc && !sqlite3_get_autocommit(usage)) sqlite3_exec(usage,"ROLLBACK",NULL,NULL,NULL);
        /* Report a clean failure only after reading the untouched rows back. */
        if (rc==DB_ERROR && !measure(usage,r->owner,r->until,&found) && same(&found,&r->impact)) rc=EXISTS;
    }
    if (!rc) *days=r->impact.days;
    cleanup_clear(r);
    return rc;
}
