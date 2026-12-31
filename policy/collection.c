#include "collection.h"
#include <openssl/crypto.h>
#include <openssl/rand.h>
#include <string.h>

/* Only the separate lab writer provisions this optional receipt index. */
int collection_index(sqlite3 *db)
{
    if (note_init(db)) return DB_ERROR;
    return sqlite3_exec(db,"CREATE INDEX IF NOT EXISTS receipt_date ON ledger(day,id,rev)"
                           " WHERE op IN (1,2)",NULL,NULL,NULL) ? DB_ERROR : OK;
}

/* A replacement or undo cancels exactly its immediate predecessor. A later
 * policy change or another independent payment does not reverse a receipt. */
#define RECEIPTS " FROM ledger AS p LEFT JOIN ledger AS n ON n.id=p.id AND n.rev=p.rev+1" \
                 " WHERE p.op IN (1,2) "
#define VOIDED "coalesce(n.op IN (2,3),0)"

static int totals(sqlite3 *db,CollectionWalk *w)
{
    sqlite3_stmt *q=NULL;
    const char *sql="SELECT coalesce(sum(p.amount),0)" RECEIPTS
                    "AND " PAID_DAY " BETWEEN ?1 AND ?2 AND NOT " VOIDED;
    if (sqlite3_prepare_v2(db,sql,-1,&q,NULL)) return DB_ERROR;
    bool ok=!sqlite3_bind_int(q,1,w->today/100*100+1) &&
        !sqlite3_bind_int(q,2,w->today) && sqlite3_step(q)==SQLITE_ROW;
    if (ok) w->collected=sqlite3_column_int64(q,0);
    if (sqlite3_finalize(q) || !ok) return DB_ERROR;
    sql="SELECT l.until_day,l.anchor,l.grace,l.fee,l.credit,l.blocked,l.forced "
        "FROM customer AS c LEFT JOIN ledger AS l ON l.id=c.id AND l.rev="
        "(SELECT max(last.rev) FROM ledger AS last WHERE last.id=c.id) WHERE c.retired=0";
    if (sqlite3_prepare_v2(db,sql,-1,&q,NULL)) return DB_ERROR;
    int step;
    while ((step=sqlite3_step(q))==SQLITE_ROW) {
        Plan p={sqlite3_column_int(q,0),sqlite3_column_int(q,1),sqlite3_column_int(q,2),
                sqlite3_column_int64(q,3),sqlite3_column_int64(q,4),
                sqlite3_column_int(q,5),sqlite3_column_int(q,6)};
        enum State state=billing_state(&p,w->today);
        if (state==INVALID || UINT64_MAX-w->credit<(uint64_t)p.credit) break;
        w->credit+=p.credit;
        w->free_plans+=p.fee==0;
        w->due+=p.fee && (state==GRACE || state==EXPIRED);
    }
    return sqlite3_finalize(q) || step!=SQLITE_DONE ? DB_ERROR : OK;
}

static int receipts(sqlite3 *db,CollectionWalk *w,CollectionPage *page)
{
    sqlite3_stmt *q=NULL;
    const char *sql="SELECT p.id,p.rev,p.amount,p.credit,p.day,p.until_day,p.months,p.op,"
        VOIDED RECEIPTS "AND (p.day,p.id,p.rev)<(?1,?2,?3) AND (?4=0 OR p.id=?4)"
        " AND (?5=0 OR " VOIDED "=?5-1)"
        " AND (?6='' OR EXISTS(SELECT 1 FROM customer c WHERE c.id=p.id AND c.retired=0"
        " AND instr(lower(c.name),lower(?6))) OR EXISTS(SELECT 1 FROM payment_note m"
        " WHERE m.id=p.id AND m.rev=p.rev AND (instr(lower(m.reference),lower(?6))"
        " OR instr(CASE m.method WHEN 1 THEN 'cash' WHEN 2 THEN 'bkash' WHEN 3 THEN 'nagad'"
        " WHEN 4 THEN 'bank' ELSE 'other' END,lower(?6)))))"
        " ORDER BY p.day DESC,p.id DESC,p.rev DESC LIMIT 4";
    if (sqlite3_prepare_v2(db,sql,-1,&q,NULL)) return DB_ERROR;
    int rc=sqlite3_bind_int(q,1,w->day) || sqlite3_bind_int64(q,2,w->owner) ||
        sqlite3_bind_int64(q,3,w->revision) || sqlite3_bind_int64(q,4,w->filter_owner) ||
        sqlite3_bind_int(q,5,w->filter) || sqlite3_bind_text(q,6,w->query,-1,SQLITE_STATIC);
    if (!rc) {
        while ((rc=sqlite3_step(q))==SQLITE_ROW) {
            if (page->count==RECEIPT_LIMIT) { page->more=true; break; }
            CollectionRow *r=&page->rows[page->count++];
            *r=(CollectionRow){sqlite3_column_int64(q,0),sqlite3_column_int64(q,1),
                sqlite3_column_int64(q,2),sqlite3_column_int64(q,3),sqlite3_column_int(q,4),
                sqlite3_column_int(q,5),sqlite3_column_int(q,6),sqlite3_column_int(q,7),
                sqlite3_column_int(q,8)};
            w->day=r->day;
            w->owner=r->owner;
            w->revision=r->revision;
        }
    }
    return sqlite3_finalize(q) || (rc!=SQLITE_DONE && !page->more) ? DB_ERROR : OK;
}

static int version(sqlite3 *db,sqlite3_int64 *value)
{
    sqlite3_stmt *q=NULL;
    if (sqlite3_prepare_v2(db,"PRAGMA main.data_version",-1,&q,NULL)) return DB_ERROR;
    int step=sqlite3_step(q);
    if (step==SQLITE_ROW) *value=sqlite3_column_int64(q,0);
    return sqlite3_finalize(q) || step!=SQLITE_ROW ? DB_ERROR : OK;
}

int collection_read(sqlite3 *db, Admin *admin, const Ticket *ticket, int64_t now,
                    int today, sqlite3_int64 owner, int filter, const unsigned char *token,
                    CollectionWalk *walk, CollectionPage *out)
{
    return collection_search("",db,admin,ticket,now,today,owner,filter,token,walk,out);
}

int collection_search(const char *query,sqlite3 *db, Admin *admin, const Ticket *ticket, int64_t now,
                    int today, sqlite3_int64 owner, int filter, const unsigned char *token,
                    CollectionWalk *walk, CollectionPage *out)
{
    if (!out || !walk) return BAD_INPUT;
    *out=(CollectionPage){0};
    if (!admin_authorized(admin,ticket,now)) return FORBIDDEN;
    if (!query || strlen(query)>NOTE_BYTES) return BAD_INPUT;
    if (!db || owner<0 || filter<0 || filter>2 || today<20000101 || today>99991231)
        return BAD_INPUT;
    if (token && (!walk->expires || now>=walk->expires || walk->today!=today ||
        strcmp(query,walk->query) || walk->filter_owner!=owner || walk->filter!=filter ||
        CRYPTO_memcmp(&walk->session,ticket,sizeof *ticket) ||
        CRYPTO_memcmp(walk->token,token,COLLECTION_TOKEN))) return STALE;
    CollectionWalk w=token ? *walk : (CollectionWalk){.filter_owner=owner,.filter=filter,
        .today=today,.day=today+1,.session=*ticket,.expires=now+60};
    strcpy(w.query,query);
    OPENSSL_cleanse(walk,sizeof *walk);
    CollectionPage page={0};
    if (sqlite3_exec(db,"BEGIN",NULL,NULL,NULL)) return DB_ERROR;
    sqlite3_int64 current=0,changes=sqlite3_total_changes64(db);
    int rc=version(db,&current);
    if (!rc && token && (w.version!=current || w.changes!=changes)) rc=STALE;
    if (!rc && !token) rc=totals(db,&w);
    if (!rc) rc=receipts(db,&w,&page);
    if (rc || sqlite3_exec(db,"COMMIT",NULL,NULL,NULL)) {
        if (sqlite3_exec(db,"ROLLBACK",NULL,NULL,NULL)) return DB_ERROR;
        return rc ? rc : DB_ERROR;
    }
    if (page.more) {
        if (RAND_bytes(w.token,COLLECTION_TOKEN)!=1) return AUTH_ERROR;
        w.version=current;
        w.changes=changes;
        *walk=w;
    }
    page.collected=w.collected;
    page.due=w.due;
    page.credit=w.credit;
    page.free_plans=w.free_plans;
    *out=page;
    OPENSSL_cleanse(&w,sizeof w);
    return OK;
}
