#include "admin.h"
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <string.h>

/* A sign-in ends an hour after its last request and 12 hours after it began.
 * Five wrong passwords bring a pause. Every further five double it, up to 16
 * minutes. So a password of six digits takes years to guess on the page. */
enum { LIFETIME=3600, LONGEST=43200, COOLDOWN=60, MAX_FAILURES=5, DOUBLINGS=4 };

static int derive(const char *password, const unsigned char salt[16], unsigned char key[32])
{
    size_t len=password ? strlen(password) : 0;
    if (len<PASSWORD_LEAST || len>256) return BAD_INPUT;
    return PKCS5_PBKDF2_HMAC(password,(int)len,salt,16,600000,EVP_sha256(),32,key)==1
        ? OK : AUTH_ERROR;
}

int admin_provision(const char *password, Verifier *out)
{
    if (!out) return BAD_INPUT;
    Verifier v={0};
    int rc=RAND_bytes(v.salt,sizeof v.salt)==1 ? derive(password,v.salt,v.digest) : AUTH_ERROR;
    if (!rc) *out=v;
    OPENSSL_cleanse(&v,sizeof v);
    return rc;
}

static void revoke(Admin *a)
{
    OPENSSL_cleanse(&a->live,sizeof a->live);
    a->expires=a->limit=0;
}

static bool tick(Admin *a, int64_t now)
{
    if (now<0 || now<a->last || now>INT64_MAX-LONGEST) {
        revoke(a);
        return false;
    }
    a->last=now;
    if (now>=a->expires) revoke(a);
    return true;
}

int admin_login(Admin *a, const Verifier *v, const char *password,
                int64_t now, Ticket *out)
{
    if (!out) return BAD_INPUT;
    *out=(Ticket){0};
    if (!a || !v || !tick(a,now)) return FORBIDDEN;
    if (now<a->retry) return THROTTLED;
    unsigned char key[32]={0};
    int rc=derive(password,v->salt,key);
    int mismatch=CRYPTO_memcmp(key,v->digest,sizeof key);
    OPENSSL_cleanse(key,sizeof key);
    if (rc==AUTH_ERROR) return rc;
    if (rc || mismatch) {
        if (++a->failures>=MAX_FAILURES) {
            a->retry=now+((int64_t)COOLDOWN<<a->pauses);
            if (a->pauses<DOUBLINGS) a->pauses++;
            a->failures=0;
        }
        return FORBIDDEN;
    }
    revoke(a);
    if (RAND_bytes(a->live.session,32)!=1 || RAND_bytes(a->live.csrf,32)!=1) {
        revoke(a);
        return AUTH_ERROR;
    }
    a->expires=now+LIFETIME;
    a->limit=now+LONGEST;
    a->failures=a->pauses=0;
    a->retry=0;
    *out=a->live;
    return OK;
}

bool admin_valid(Admin *a, const Ticket *t, int64_t now)
{
    if (!a || !t || !tick(a,now) || !a->expires) return false;
    int bad=CRYPTO_memcmp(t->session,a->live.session,32);
    bad|=CRYPTO_memcmp(t->csrf,a->live.csrf,32);
    return !bad;
}

bool admin_authorized(Admin *a, const Ticket *t, int64_t now)
{
    if (!admin_valid(a,t,now)) return false;
    int64_t end=now+LIFETIME<a->limit ? now+LIFETIME : a->limit;
    if (end>a->expires) a->expires=end;
    return true;
}

int admin_logout(Admin *a, const Ticket *t, int64_t now)
{
    if (!admin_authorized(a,t,now)) return FORBIDDEN;
    revoke(a);
    return OK;
}

/* One record per call, stable ID cursor. Profile and ledger share one snapshot. */
int admin_next_customer(Admin *a, const Ticket *t, int64_t now,
                        sqlite3 *db, sqlite3_int64 after, CustomerView *out)
{
    if (!out) return BAD_INPUT;
    *out=(CustomerView){0};
    if (!admin_authorized(a,t,now)) return FORBIDDEN;
    if (!db || after<0) return BAD_INPUT;
    if (sqlite3_exec(db,"BEGIN",NULL,NULL,NULL)) return DB_ERROR;
    sqlite3_stmt *s=NULL;
    CustomerView view={0};
    int rc=DB_ERROR;
    const char *sql="SELECT id FROM customer WHERE retired=0 AND id>? ORDER BY id LIMIT 1";
    if (!sqlite3_prepare_v2(db,sql,-1,&s,NULL) && !sqlite3_bind_int64(s,1,after)) {
        int step=sqlite3_step(s);
        if (step==SQLITE_DONE) rc=MISSING;
        if (step==SQLITE_ROW) {
            sqlite3_int64 id=sqlite3_column_int64(s,0);
            Entry e;
            if (!registry_profile(db,id,&view.profile) && !store_latest(db,id,&e)) {
                view.account=e.account;
                rc=OK;
            }
        }
    }
    sqlite3_finalize(s);
    if (rc==DB_ERROR || sqlite3_exec(db,"COMMIT",NULL,NULL,NULL)) {
        sqlite3_exec(db,"ROLLBACK",NULL,NULL,NULL);
        return DB_ERROR;
    }
    if (!rc) *out=view;
    return rc;
}

int admin_next_device(Admin *a, const Ticket *t, int64_t now, sqlite3 *db,
                      sqlite3_int64 owner, sqlite3_int64 after, Binding *out)
{
    if (!out) return BAD_INPUT;
    *out=(Binding){0};
    if (!admin_authorized(a,t,now)) return FORBIDDEN;
    return registry_next_device(db,owner,after,out);
}

int admin_billing_entry(Admin *a, const Ticket *t, int64_t now, sqlite3 *db,
                        sqlite3_int64 owner, sqlite3_int64 before, Entry *out)
{
    if (!out) return BAD_INPUT;
    *out=(Entry){0};
    if (!admin_authorized(a,t,now)) return FORBIDDEN;
    if (!db || owner<=0 || before<0) return BAD_INPUT;
    if (sqlite3_exec(db,"BEGIN",NULL,NULL,NULL)) return DB_ERROR;
    Profile profile;
    Entry entry;
    int rc=registry_profile(db,owner,&profile);
    if (!rc) rc=store_before(db,owner,before,&entry);
    if (rc || sqlite3_exec(db,"COMMIT",NULL,NULL,NULL)) {
        if (sqlite3_exec(db,"ROLLBACK",NULL,NULL,NULL)) return DB_ERROR;
        return rc ? rc : DB_ERROR;
    }
    *out=entry;
    return OK;
}
