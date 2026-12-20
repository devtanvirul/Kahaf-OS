#include "../backend/admin.h"
#include <openssl/crypto.h>
#include <string.h>

/* One instance per host process. The HTTPS adapter serializes all calls. */
static sqlite3 *db;
static Admin worker;
static Verifier verifier;

_Static_assert(sizeof(Verifier)==48 && sizeof(Ticket)==64,"unsupported credential layout");

int host_provision(const char *password, Verifier *out)
{
    return admin_provision(password,out);
}

void host_close(void)
{
    if (db) sqlite3_close(db);
    db=NULL;
    OPENSSL_cleanse(&worker,sizeof worker);
    OPENSSL_cleanse(&verifier,sizeof verifier);
}

int host_open(const char *path, const Verifier *v)
{
    if (db || !path || !v) return BAD_INPUT;
    sqlite3_stmt *s=NULL;
    int rc=DB_ERROR;
    if (!sqlite3_open_v2(path,&db,SQLITE_OPEN_READONLY,NULL) &&
        !sqlite3_exec(db,"PRAGMA query_only=ON; PRAGMA trusted_schema=OFF",NULL,NULL,NULL) &&
        !sqlite3_prepare_v2(db,"SELECT application_id,user_version FROM "
            "pragma_application_id,pragma_user_version WHERE EXISTS "
            "(SELECT 1 FROM sqlite_schema WHERE type='table' AND name='customer')",
            -1,&s,NULL) && sqlite3_step(s)==SQLITE_ROW &&
        sqlite3_column_int64(s,0)==1262572358 && sqlite3_column_int64(s,1)==2) {
        verifier=*v;
        rc=OK;
    }
    sqlite3_finalize(s);
    if (rc) host_close();
    return rc;
}

int host_login(const char *password, int64_t now, Ticket *ticket)
{
    return db ? admin_login(&worker,&verifier,password,now,ticket) : DB_ERROR;
}

int host_logout(const Ticket *ticket, int64_t now)
{
    return admin_logout(&worker,ticket,now);
}

/* Output is copied into caller-owned fixed-size buffers only on success. */
int host_customer(const Ticket *ticket, int64_t now, int64_t after, int day,
                  int64_t fields[6], char name[129], char phone[33])
{
    CustomerView view;
    int rc=admin_next_customer(&worker,ticket,now,db,after,&view);
    if (rc) return rc;
    Plan p=view.account.plan;
    fields[0]=view.profile.id;
    fields[1]=view.profile.count;
    fields[2]=view.profile.cap;
    fields[3]=p.fee;
    fields[4]=p.end;
    fields[5]=billing_state(&p,day);
    memcpy(name,view.profile.name,129);
    memcpy(phone,view.profile.phone,33);
    return OK;
}

int host_device(const Ticket *ticket, int64_t now, int64_t owner, int64_t after,
                int64_t *id, char mac[13])
{
    Binding b;
    int rc=admin_next_device(&worker,ticket,now,db,owner,after,&b);
    if (rc) return rc;
    *id=b.id;
    memcpy(mac,b.mac,13);
    return OK;
}
