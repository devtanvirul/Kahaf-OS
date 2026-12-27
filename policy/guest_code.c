#include "guest_code.h"
#include <string.h>

/* Base 37 with digits from 1, so codes of every length differ. */
sqlite3_int64 guest_number(const char *text)
{
    sqlite3_int64 number=0;
    int count=0;
    for (const unsigned char *s=(const unsigned char *)text;*s;s++) {
        int digit;
        if (*s==' ' || *s=='-') continue;
        if (*s>='0' && *s<='9') digit=*s-'0';
        else if (*s>='A' && *s<='Z') digit=*s-'A'+10;
        else if (*s>='a' && *s<='z') digit=*s-'a'+10;
        else if (s[0]==0xe0 && s[1]==0xa7 && s[2]>=0xa6 && s[2]<=0xaf) {
            digit=s[2]-0xa6;
            s+=2;
        } else return 0;
        if (++count>GUEST_MOST) return 0;
        number=number*37+digit+1;
    }
    return count<GUEST_LEAST ? 0 : number;
}

bool guest_text(sqlite3_int64 number,char out[GUEST_MOST+1])
{
    char back[GUEST_MOST];
    int n=0;
    for (;number>0 && n<GUEST_MOST;number/=37) {
        int digit=(int)(number%37)-1;
        if (digit<0) return false;
        back[n++]="0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ"[digit];
    }
    if (number || n<GUEST_LEAST) return false;
    for (int i=0;i<n;i++) out[i]=back[n-1-i];
    out[n]=0;
    return true;
}

int guest_list(sqlite3 *db,sqlite3_int64 after,GuestCode *out,int most)
{
    sqlite3_stmt *q=NULL;
    if (sqlite3_prepare_v2(db,"SELECT owner,seen_day FROM portal_ack JOIN customer ON id=owner "
        "WHERE paid_through=-1 AND owner>? AND retired=0 ORDER BY owner",-1,&q,NULL)) return DB_ERROR;
    int count=0,step=sqlite3_bind_int64(q,1,after) ? SQLITE_ERROR : SQLITE_DONE;
    if (step==SQLITE_DONE) while (count<most && (step=sqlite3_step(q))==SQLITE_ROW) {
        out[count].owner=sqlite3_column_int64(q,0);
        if (guest_text(sqlite3_column_int64(q,1),out[count].code)) count++;
    }
    bool ok=step==SQLITE_ROW || step==SQLITE_DONE;
    return sqlite3_finalize(q) || !ok ? DB_ERROR : count;
}

/* The free customer other than except that has this code, or 0. With today only
 * one whose internet is on. The code of a customer who pays now is asleep. */
static int holder(sqlite3 *db,sqlite3_int64 number,sqlite3_int64 except,int today,sqlite3_int64 *owner)
{
    sqlite3_stmt *q=NULL;
    *owner=0;
    if (sqlite3_prepare_v2(db,"SELECT owner FROM portal_ack JOIN customer ON id=owner "
        "WHERE paid_through=-1 AND (?1=0 OR seen_day=?1) AND owner<>?2 AND retired=0 ORDER BY owner",-1,&q,NULL)) return DB_ERROR;
    int rc=sqlite3_bind_int64(q,1,number) || sqlite3_bind_int64(q,2,except) ? DB_ERROR : OK,step=SQLITE_DONE;
    while (!rc && !*owner && (step=sqlite3_step(q))==SQLITE_ROW) {
        Entry e;
        sqlite3_int64 id=sqlite3_column_int64(q,0);
        rc=store_latest(db,(uint64_t)id,&e);
        if (!rc && !e.account.plan.fee && (!today || billing_state(&e.account.plan,today)==FREE)) *owner=id;
    }
    if (!rc && step!=SQLITE_ROW && step!=SQLITE_DONE) rc=DB_ERROR;
    return sqlite3_finalize(q) ? DB_ERROR : rc;
}

static int run(sqlite3 *db,const char *sql,sqlite3_int64 a,sqlite3_int64 b)
{
    sqlite3_stmt *q=NULL;
    int rc=sqlite3_prepare_v2(db,sql,-1,&q,NULL) || sqlite3_bind_int64(q,1,a) ||
        (sqlite3_bind_parameter_count(q)>1 && sqlite3_bind_int64(q,2,b)) || sqlite3_step(q)!=SQLITE_DONE ? DB_ERROR : OK;
    return sqlite3_finalize(q) ? DB_ERROR : rc;
}

static int save(sqlite3 *db,sqlite3_int64 owner,sqlite3_int64 number)
{
    Profile p;
    Entry e;
    sqlite3_int64 other;
    char text[GUEST_MOST+1];
    int rc=registry_profile(db,owner,&p);
    if (rc) return rc;
    if (number) {
        if (!guest_text(number,text)) return BAD_INPUT;
        if ((rc=store_latest(db,(uint64_t)owner,&e))) return rc;
        if (e.account.plan.fee) return BAD_INPUT;
        if ((rc=holder(db,number,owner,0,&other))) return rc;
        if (other) return EXISTS;
        /* Codes that sleep, of customers who pay now or are deleted. */
        if ((rc=run(db,"DELETE FROM portal_ack WHERE paid_through=-1 AND seen_day=?",number,0))) return rc;
    }
    rc=run(db,"DELETE FROM portal_ack WHERE paid_through=-1 AND owner=?",owner,0);
    return rc || !number ? rc : run(db,"INSERT INTO portal_ack VALUES(?,-1,?)",owner,number);
}

int guest_save(sqlite3 *db,sqlite3_int64 owner,sqlite3_int64 number)
{
    if (!db || owner<=0 || number<0) return BAD_INPUT;
    if (sqlite3_exec(db,"BEGIN IMMEDIATE",NULL,NULL,NULL)) return DB_ERROR;
    int rc=save(db,owner,number);
    if (!rc && sqlite3_exec(db,"COMMIT",NULL,NULL,NULL)) rc=DB_ERROR;
    if (rc) sqlite3_exec(db,"ROLLBACK",NULL,NULL,NULL);
    return rc;
}

bool guest_offered(sqlite3 *db,int today)
{
    sqlite3_int64 owner;
    return !holder(db,0,0,today,&owner) && owner;
}

int guest_join(sqlite3 *db,sqlite3_int64 number,const char *mac,int today)
{
    sqlite3_int64 owner;
    Profile p;
    if (!db || number<=0 || !mac || today<=0) return BAD_INPUT;
    int rc=holder(db,number,0,today,&owner);
    if (!rc && !owner) rc=MISSING;
    if (!rc) rc=registry_profile(db,owner,&p);
    if (rc) return rc;
    if (p.count>=p.cap) return DEVICE_LIMIT;
    sqlite3_stmt *q=NULL;
    if (sqlite3_prepare_v2(db,"SELECT coalesce(max(id),0)+1 FROM device",-1,&q,NULL)) return DB_ERROR;
    sqlite3_int64 device=sqlite3_step(q)==SQLITE_ROW ? sqlite3_column_int64(q,0) : 0;
    if (sqlite3_finalize(q) || device<=0) return DB_ERROR;
    /* The registry checks the version, the limit and the address once more in
     * its own transaction, so a change by the owner in between wins. */
    return registry_change(db,&(ChangeSet){.change=ATTACH,.customer=owner,.expected=p.version,
        .request=p.request+1,.device=device,.day=today,.mac=mac});
}
