#include "portal_settings.h"
#include <string.h>

int portal_init(sqlite3 *db)
{
    if (portal_settings_init(db)) return DB_ERROR;
    return sqlite3_exec(db,"CREATE TABLE IF NOT EXISTS portal_ack("
        "owner INTEGER NOT NULL REFERENCES customer(id),paid_through INTEGER NOT NULL,"
        "seen_day INTEGER NOT NULL,PRIMARY KEY(owner,paid_through)) STRICT, WITHOUT ROWID",
        NULL,NULL,NULL) ? DB_ERROR : OK;
}

static int seen(sqlite3 *db,sqlite3_int64 owner,int end,int today,bool *pending)
{
    sqlite3_stmt *q=NULL;
    if (sqlite3_prepare_v2(db,"SELECT seen_day FROM portal_ack WHERE owner=? AND paid_through=?",
                           -1,&q,NULL)) return DB_ERROR;
    int rc=DB_ERROR;
    if (!sqlite3_bind_int64(q,1,owner) && !sqlite3_bind_int(q,2,end)) {
        int step=sqlite3_step(q);
        if (step==SQLITE_ROW) rc=sqlite3_column_int(q,0)>today ? CLOCK_BACK : OK;
        if (step==SQLITE_DONE) {
            *pending=true;
            rc=OK;
        }
    }
    return sqlite3_finalize(q) ? DB_ERROR : rc;
}

static int snapshot(sqlite3 *db,const Station *s,int today,Notice *n,PortalSettings *settings)
{
    if (!s || s->owner<=0 || s->device<=0 || s->mac[12]) return BAD_INPUT;
    Binding b;
    Profile p;
    Entry e;
    int rc=registry_next_device(db,s->owner,s->device-1,&b);
    if (rc) return rc;
    if (b.id!=s->device || strcmp(b.mac,s->mac)) return MISSING;
    if ((rc=registry_profile(db,s->owner,&p)) || (rc=store_latest(db,s->owner,&e))) return rc;
    if (today<e.account.last_day) return CLOCK_BACK;
    sqlite3_stmt *q=NULL;
    if (sqlite3_prepare_v2(db,"SELECT day FROM customer WHERE id=?",-1,&q,NULL)) return DB_ERROR;
    if (sqlite3_bind_int64(q,1,s->owner) || sqlite3_step(q)!=SQLITE_ROW) rc=DB_ERROR;
    else if (today<sqlite3_column_int(q,0)) rc=CLOCK_BACK;
    if (sqlite3_finalize(q)) return DB_ERROR;
    if (rc) return rc;
    billing_settled(&e.account,today);
    Plan plan=e.account.plan;
    enum State state=billing_state(&plan,today);
    if (state==INVALID) return BAD_INPUT;
    memcpy(n->name,p.name,sizeof n->name);
    memcpy(n->phone,p.phone,sizeof n->phone);
    if (state==BLOCKED) return OK;
    n->fee=plan.fee;
    if (state==ACTIVE || state==FREE) {
        n->access=ALLOW;
        n->end=plan.end;
        n->left=plan.fee ? billing_days(today,plan.end) : -1;
        n->revision=e.account.revision;
        if (e.op==PAY || e.op==CORRECT) n->paid=e.amount;
        return OK;
    }
    n->access=state==GRACE ? ALLOW_GRACE : NOTICE_ONLY;
    if (portal_settings_read(db,settings)) return DB_ERROR;
    n->settings_revision=settings->revision;
    n->station=*s;
    n->version=p.version;
    n->revision=e.account.revision;
    n->end=plan.end;
    n->credit=plan.credit;
    n->months=billing_months(&e.account,today);
    n->periods=billing_periods(&e.account,today);
    if (n->months || n->periods>1) {
        n->plan=plan;
        if (!n->months && e.account.bill_day) n->plan.anchor=e.account.bill_day;
    }
    n->extra_days=billing_overdue(&e.account,today);
    if ((rc=billing_charge(&e.account,today,&n->extra)) ||
        (rc=billing_total(&e.account,today,1,&n->bill))) return rc;
    n->due=plan.end;
    n->left=-1;
    if (state==GRACE) {
        n->due=billing_grace_end(&plan);
        if (n->due<0) return RANGE_ERROR;
        n->days=billing_days(plan.end,today);
        if (n->due) n->left=billing_days(today,n->due);
        return seen(db,s->owner,plan.end,today,&n->pending);
    }
    if (plan.forced) {
        /* Find the first forced event in the current uninterrupted run. */
        if (sqlite3_prepare_v2(db,"SELECT day FROM ledger WHERE id=?1 AND forced=1 AND rev>"
            "coalesce((SELECT max(rev) FROM ledger WHERE id=?1 AND forced=0),-1) ORDER BY rev LIMIT 1",
            -1,&q,NULL)) return DB_ERROR;
        if (sqlite3_bind_int64(q,1,s->owner) || sqlite3_step(q)!=SQLITE_ROW) rc=DB_ERROR;
        else if (sqlite3_column_int(q,0)) n->due=sqlite3_column_int(q,0);
        if (sqlite3_finalize(q)) rc=DB_ERROR;
    }
    else if (n->months) n->due=billing_grace_end(&plan);
    if (!rc) n->days=billing_days(n->due,today);
    n->left=0;
    return rc;
}

int portal_read(sqlite3 *db,const Station *s,int today,Notice *out)
{
    PortalSettings settings;
    return portal_display(db,s,today,out,&settings);
}

int portal_display(sqlite3 *db,const Station *s,int today,Notice *out,PortalSettings *settings)
{
    if (!out || !settings) return BAD_INPUT;
    *out=(Notice){0};
    *settings=(PortalSettings){0};
    if (!db || sqlite3_exec(db,"BEGIN",NULL,NULL,NULL)) return DB_ERROR;
    Notice n={0};
    int rc=snapshot(db,s,today,&n,settings);
    if (sqlite3_exec(db,"ROLLBACK",NULL,NULL,NULL)) return DB_ERROR;
    if (!rc) *out=n;
    return rc;
}

int portal_ack(sqlite3 *db,const Station *s,int today,const Notice *displayed)
{
    if (!db || !displayed || !displayed->pending || displayed->access!=ALLOW_GRACE) return BAD_INPUT;
    if (sqlite3_exec(db,"BEGIN IMMEDIATE",NULL,NULL,NULL)) return DB_ERROR;
    Notice now={0};
    PortalSettings settings;
    int rc=snapshot(db,s,today,&now,&settings);
    if (!rc && (!now.pending || s->owner!=displayed->station.owner || s->device!=displayed->station.device ||
        memcmp(s->mac,displayed->station.mac,13) || now.version!=displayed->version ||
        now.settings_revision!=displayed->settings_revision || now.revision!=displayed->revision || now.end!=displayed->end)) rc=STALE;
    if (!rc) {
        sqlite3_stmt *q=NULL;
        if (sqlite3_prepare_v2(db,"INSERT INTO portal_ack VALUES(?,?,?)",-1,&q,NULL) ||
            sqlite3_bind_int64(q,1,s->owner) || sqlite3_bind_int(q,2,now.end) ||
            sqlite3_bind_int(q,3,today) || sqlite3_step(q)!=SQLITE_DONE) rc=DB_ERROR;
        if (sqlite3_finalize(q)) rc=DB_ERROR;
    }
    if (!rc && sqlite3_exec(db,"COMMIT",NULL,NULL,NULL)) rc=DB_ERROR;
    if (rc) sqlite3_exec(db,"ROLLBACK",NULL,NULL,NULL);
    return rc;
}

/* Trusted ingress supplies observed L2 identity separately from the
 * socket peer. An HTTP header can never supply either identifier. */
int portal_resolve(sqlite3 *db,LeaseTable *leases,uint64_t now,uint32_t peer,
                   const uint8_t mac[6],Station *out)
{
    if (!out) return BAD_INPUT;
    *out=(Station){0};
    if (!db || !leases || leases->count>LEASE_LIMIT || !now || !mac) return BAD_INPUT;
    const Lease *lease=lease_lookup(leases,mac,now);
    if (!lease || lease->address!=peer) return MISSING;
    Station s={0};
    for (int i=0;i<6;i++) snprintf(s.mac+i*2,3,"%02X",(unsigned)mac[i]);
    sqlite3_stmt *q=NULL;
    if (sqlite3_prepare_v2(db,"SELECT d.owner,d.id FROM device d JOIN customer c ON c.id=d.owner "
        "WHERE d.mac=? AND c.retired=0",-1,&q,NULL)) return DB_ERROR;
    int rc=DB_ERROR;
    if (!sqlite3_bind_text(q,1,s.mac,-1,SQLITE_STATIC)) {
        int step=sqlite3_step(q);
        if (step==SQLITE_ROW) {
            s.owner=sqlite3_column_int64(q,0);
            s.device=sqlite3_column_int64(q,1);
            rc=OK;
        } else if (step==SQLITE_DONE) rc=MISSING;
    }
    if (sqlite3_finalize(q)) return DB_ERROR;
    if (!rc) *out=s;
    return rc;
}
