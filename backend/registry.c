#include "registry.h"
#include "storage_internal.h"
#include <string.h>

static const char upgrade[] =
    "CREATE TABLE customer(id INTEGER PRIMARY KEY, origin INTEGER DEFAULT 0 CHECK(origin=0),"
    "name TEXT NOT NULL, phone TEXT NOT NULL, cap INTEGER NOT NULL CHECK(cap>0),"
    "version INTEGER NOT NULL DEFAULT 0, request INTEGER NOT NULL DEFAULT 0,"
    "day INTEGER NOT NULL DEFAULT 0, retired INTEGER NOT NULL DEFAULT 0,"
    "FOREIGN KEY(id,origin) REFERENCES ledger(id,rev)) STRICT;"
    "INSERT INTO customer(id,name,phone,cap) SELECT id,'','',1 FROM ledger WHERE rev=0;"
    "CREATE TABLE device(id INTEGER PRIMARY KEY, owner INTEGER NOT NULL REFERENCES customer(id),"
    "mac TEXT UNIQUE CHECK(length(mac)=12)) STRICT;"
    "CREATE INDEX by_owner ON device(owner) WHERE mac IS NOT NULL;"
    "CREATE TABLE audit(owner INTEGER REFERENCES customer(id),version INTEGER,"
    "request INTEGER NOT NULL,day INTEGER NOT NULL,action INTEGER NOT NULL,"
    "device_id INTEGER REFERENCES device(id),old_mac TEXT,new_mac TEXT,"
    "PRIMARY KEY(owner,version),UNIQUE(owner,request)) STRICT, WITHOUT ROWID;"
    "CREATE TRIGGER retired_guard BEFORE INSERT ON ledger WHEN EXISTS("
    "SELECT 1 FROM customer WHERE id=NEW.id AND retired=1) "
    "BEGIN SELECT RAISE(ABORT,'retired'); END;"
    "PRAGMA user_version=2;";

static int exec_sql(sqlite3 *db, const char *sql)
{
    return sqlite3_exec(db,sql,NULL,NULL,NULL)==SQLITE_OK ? OK : DB_ERROR;
}

static int finish(sqlite3 *db, int rc)
{
    if (!rc) rc=exec_sql(db,"COMMIT");
    if (rc) exec_sql(db,"ROLLBACK");
    return rc;
}

static int version(sqlite3 *db)
{
    sqlite3_stmt *s=NULL;
    if (sqlite3_prepare_v2(db,"PRAGMA user_version",-1,&s,NULL)) return -1;
    int v=sqlite3_step(s)==SQLITE_ROW ? sqlite3_column_int64(s,0) : -1;
    sqlite3_finalize(s);
    return v;
}

int registry_upgrade(sqlite3 *db)
{
    if (!db) return BAD_INPUT;
    if (exec_sql(db,"BEGIN IMMEDIATE")) return DB_ERROR;
    int v=version(db);
    if (v==2) return finish(db,OK);
    if (v!=1 || storage_expand_ledger(db) || exec_sql(db,upgrade))
        return finish(db,DB_ERROR);
    return finish(db,OK);
}

/* Accept a compact address or six octets separated consistently by : or -. */
bool registry_mac(const char *src, char out[13])
{
    if (!src) return false;
    size_t n=strlen(src);
    if (n!=12 && n!=17) return false;
    if (n==17 && src[2]!=':' && src[2]!='-') return false;
    const char *hex="0123456789ABCDEF";
    for (int i=0,j=0;i<12;i++) {
        if (i && i%2==0 && n==17 && src[j++]!=src[2]) return false;
        char ch=src[j++];
        if (ch>='a' && ch<='f') ch=(char)(ch-'a'+'A');
        if (!strchr(hex,ch)) return false;
        out[i]=ch;
    }
    out[12]=0;
    return !((strchr(hex,out[1])-hex) & 1) && strcmp(out,"000000000000");
}

/* Every write uses fixed SQL and bound values. */
static int write_row(sqlite3 *db, const char *sql, const ChangeSet *c, const char *mac)
{
    sqlite3_stmt *s=NULL;
    if (sqlite3_prepare_v2(db,sql,-1,&s,NULL)) return DB_ERROR;
    sqlite3_int64 nums[]={c->customer,c->request,c->day,c->change,
                          c->device,c->cap};
    bool profile=c->change==EDIT || c->change==ENROLL;
    const char *strings[]={profile ? c->name : NULL,profile ? c->phone : NULL,mac};
    int rc=OK;
    int count=sqlite3_bind_parameter_count(s);
    for (int i=0;i<count;i++) {
        int err=i<6 ? sqlite3_bind_int64(s,i+1,nums[i]) :
            sqlite3_bind_text(s,i+1,strings[i-6],-1,SQLITE_STATIC);
        if (err) rc=DB_ERROR;
    }
    if (!rc && sqlite3_step(s)!=SQLITE_DONE) {
        int err=sqlite3_extended_errcode(db);
        rc=(err==SQLITE_CONSTRAINT_UNIQUE || err==SQLITE_CONSTRAINT_PRIMARYKEY)
            ? EXISTS : DB_ERROR;
    }
    sqlite3_finalize(s);
    return rc;
}

static int check_owner(sqlite3 *db, const ChangeSet *c)
{
    const char *sql="SELECT version,request,day,retired,cap,"
        "(SELECT count(*) FROM device WHERE owner=?1 AND mac IS NOT NULL)"
        " FROM customer WHERE id=?1";
    sqlite3_stmt *s=NULL;
    if (sqlite3_prepare_v2(db,sql,-1,&s,NULL)) return DB_ERROR;
    int step=sqlite3_bind_int64(s,1,c->customer) ? -1 : sqlite3_step(s);
    int rc=step==SQLITE_DONE ? MISSING : DB_ERROR;
    if (step==SQLITE_ROW) {
        if (c->request<=sqlite3_column_int64(s,1)) rc=REPLAY;
        else if (sqlite3_column_int64(s,3)) rc=MISSING;
        else if (c->expected!=sqlite3_column_int64(s,0)) rc=STALE;
        else if (c->day<sqlite3_column_int64(s,2)) rc=CLOCK_BACK;
        else {
            sqlite3_int64 used=sqlite3_column_int64(s,5);
            rc=((c->change==ATTACH && used>=sqlite3_column_int64(s,4)) ||
                (c->change==EDIT && used>c->cap)) ? DEVICE_LIMIT : OK;
        }
    }
    sqlite3_finalize(s);
    return rc;
}

static int mutate(sqlite3 *db, const ChangeSet *c, const char *mac)
{
    int rc;
    if (c->change==ENROLL) {
        rc=storage_initial(db,c->customer,c->plan);
        if (rc) return rc;
        rc=write_row(db,"INSERT INTO customer(id,name,phone,cap) VALUES(?1,?7,?8,?6)",c,NULL);
        if (rc) return rc;
    }
    rc=check_owner(db,c);
    if (rc) return rc;

    /* Record the old binding while it still exists. All writes roll back together. */
    if (c->change==REPLACE_MAC || c->change==DETACH) {
        rc=write_row(db,"INSERT INTO audit SELECT owner,version+1,?2,?3,?4,?5,mac,?9 "
            "FROM device JOIN customer ON customer.id=owner "
            "WHERE owner=?1 AND device.id=?5 AND mac IS NOT NULL",c,mac);
        if (rc) return rc;
        if (!sqlite3_changes(db)) return MISSING;
        rc=write_row(db,"UPDATE device SET mac=?9 WHERE id=?5 AND owner=?1 AND mac IS NOT ?9",c,mac);
        if (!rc && !sqlite3_changes(db)) rc=BAD_INPUT;
    } else {
        if (c->change==EDIT)
            rc=write_row(db,"UPDATE customer SET name=?7,phone=?8,cap=?6 WHERE id=?1",c,NULL);
        if (c->change==ATTACH)
            rc=write_row(db,"INSERT INTO device(id,owner,mac) VALUES(?5,?1,?9)",c,mac);
        if (c->change==RETIRE) {
            rc=write_row(db,"UPDATE device SET mac=NULL WHERE owner=?1",c,NULL);
            if (!rc) rc=write_row(db,"UPDATE customer SET name='',phone='',retired=1 WHERE id=?1",c,NULL);
        }
        if (!rc) rc=write_row(db,"INSERT INTO audit SELECT id,version+1,?2,?3,?4,"
            "NULLIF(?5,0),NULL,?9 FROM customer WHERE id=?1",c,mac);
    }
    if (rc) return rc;
    return write_row(db,"UPDATE customer SET version=version+1,request=?2,day=?3 WHERE id=?1",c,NULL);
}

int registry_change(sqlite3 *db, const ChangeSet *c)
{
    if (!db || !c || c->customer<=0 || c->request<=0 || c->expected<0 ||
        c->change<ENROLL || c->change>RETIRE) return BAD_INPUT;
    Plan calendar={.end=c->day,.anchor=1};
    if (billing_state(&calendar,c->day)==INVALID) return BAD_INPUT;
    bool binding=c->change==ATTACH || c->change==REPLACE_MAC || c->change==DETACH;
    if (binding ? c->device<=0 : c->device!=0) return BAD_INPUT;
    if (c->change==ENROLL || c->change==EDIT) {
        if (!c->name || !c->name[strspn(c->name," \t\r\n")] || strlen(c->name)>128 ||
            !c->phone || strlen(c->phone)>32 || c->cap<1) return BAD_INPUT;
    }
    char buf[13];
    const char *mac=NULL;
    if (c->change==ATTACH || c->change==REPLACE_MAC) {
        if (!registry_mac(c->mac,buf)) return BAD_INPUT;
        mac=buf;
    }
    if (exec_sql(db,"BEGIN IMMEDIATE")) return DB_ERROR;
    return finish(db,mutate(db,c,mac));
}

int registry_retire(sqlite3 *db, const ChangeSet *list, int count)
{
    if (!db || !list || count<1) return BAD_INPUT;
    for (int i=0;i<count;i++) {
        const ChangeSet *c=list+i;
        Plan calendar={.end=c->day,.anchor=1};
        if (c->change!=RETIRE || c->customer<=0 || c->request<=0 || c->expected<0 || c->device ||
            billing_state(&calendar,c->day)==INVALID) return BAD_INPUT;
    }
    if (exec_sql(db,"BEGIN IMMEDIATE")) return DB_ERROR;
    int rc=OK;
    for (int i=0;!rc && i<count;i++) rc=mutate(db,list+i,NULL);
    return finish(db,rc);
}

int registry_access(sqlite3 *db, const char *mac, int day, enum Access *result)
{
    if (!result) return BAD_INPUT;
    *result=DENY;
    char buf[13];
    if (!db || !registry_mac(mac,buf)) return BAD_INPUT;
    if (exec_sql(db,"BEGIN")) return DB_ERROR;
    sqlite3_stmt *s=NULL;
    const char *sql="SELECT owner,day FROM device JOIN customer ON customer.id=owner "
        "WHERE mac=? AND retired=0";
    if (sqlite3_prepare_v2(db,sql,-1,&s,NULL)) return finish(db,DB_ERROR);
    int step=sqlite3_bind_text(s,1,buf,-1,SQLITE_STATIC) ? -1 : sqlite3_step(s);
    sqlite3_int64 id=step==SQLITE_ROW ? sqlite3_column_int64(s,0) : 0;
    bool past=step==SQLITE_ROW && day<sqlite3_column_int64(s,1);
    sqlite3_finalize(s);
    if (past) return finish(db,CLOCK_BACK);
    if (step==SQLITE_DONE) return finish(db,OK);
    if (step!=SQLITE_ROW) return finish(db,DB_ERROR);
    Entry e;
    int rc=store_latest(db,id,&e);
    if (rc) return finish(db,rc);
    if (day<e.account.last_day) return finish(db,CLOCK_BACK);
    enum State state=billing_state(&e.account.plan,day);
    if (state==INVALID) return finish(db,BAD_INPUT);
    rc=finish(db,OK);
    if (!rc) {
        if (state==ACTIVE || state==FREE) *result=ALLOW;
        if (state==GRACE) *result=ALLOW_GRACE;
        if (state==EXPIRED) *result=NOTICE_ONLY;
    }
    return rc;
}

static bool copy_field(sqlite3_stmt *s, int col, char *dest, size_t size)
{
    const unsigned char *text=sqlite3_column_text(s,col);
    if (!text) return false;
    size_t len=strlen((const char *)text);
    if (len>=size) return false;
    memcpy(dest,text,len+1);
    return true;
}

int registry_profile(sqlite3 *db, sqlite3_int64 id, Profile *out)
{
    if (!db || id<=0 || !out) return BAD_INPUT;
    const char *sql="SELECT version,request,cap,name,phone,"
        "(SELECT count(*) FROM device WHERE owner=?1 AND mac IS NOT NULL)"
        " FROM customer WHERE id=?1 AND retired=0";
    sqlite3_stmt *s=NULL;
    if (sqlite3_prepare_v2(db,sql,-1,&s,NULL)) return DB_ERROR;
    int step=sqlite3_bind_int64(s,1,id) ? -1 : sqlite3_step(s);
    int rc=step==SQLITE_DONE ? MISSING : DB_ERROR;
    Profile p={.id=id};
    if (step==SQLITE_ROW && copy_field(s,3,p.name,sizeof p.name) &&
        copy_field(s,4,p.phone,sizeof p.phone)) {
        p.version=sqlite3_column_int64(s,0);
        p.request=sqlite3_column_int64(s,1);
        p.cap=sqlite3_column_int64(s,2);
        p.count=sqlite3_column_int64(s,5);
        *out=p;
        rc=OK;
    }
    sqlite3_finalize(s);
    return rc;
}

int registry_next_device(sqlite3 *db, sqlite3_int64 owner, sqlite3_int64 after,
                         Binding *out)
{
    if (!db || owner<=0 || after<0 || !out) return BAD_INPUT;
    const char *sql="SELECT id,mac FROM device WHERE owner=? AND id>? AND mac IS NOT NULL"
        " ORDER BY id LIMIT 1";
    sqlite3_stmt *s=NULL;
    if (sqlite3_prepare_v2(db,sql,-1,&s,NULL)) return DB_ERROR;
    int step=(sqlite3_bind_int64(s,1,owner) || sqlite3_bind_int64(s,2,after))
        ? -1 : sqlite3_step(s);
    int rc=step==SQLITE_DONE ? MISSING : DB_ERROR;
    Binding b={0};
    if (step==SQLITE_ROW && copy_field(s,1,b.mac,sizeof b.mac)) {
        b.id=sqlite3_column_int64(s,0);
        *out=b;
        rc=OK;
    }
    sqlite3_finalize(s);
    return rc;
}
