#include "admin.h"
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <openssl/rand.h>
#include <string.h>

/* A sign-in ends an hour after its last request and 12 hours after it began.
 * Five wrong passwords bring a pause. Every further five double it, up to 16
 * minutes. So a password of six digits takes years to guess on the page. */
enum { LIFETIME=3600, LONGEST=43200, COOLDOWN=60, MAX_FAILURES=5, DOUBLINGS=4, STAY=30*86400, WATCH=180*86400, BOT=20*365*86400 };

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

/* One session at a time. */
static int begin(Admin *a, int64_t now, Ticket *out)
{
    revoke(a);
    if (RAND_bytes(a->live.session,32)!=1 || RAND_bytes(a->live.csrf,32)!=1) {
        revoke(a);
        return AUTH_ERROR;
    }
    a->expires=now+LIFETIME;
    a->limit=now+LONGEST;
    *out=a->live;
    return OK;
}

int admin_confirm(Admin *a, const Verifier *v, const char *password, int64_t now)
{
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
    a->failures=a->pauses=0;
    a->retry=0;
    return OK;
}

int admin_login(Admin *a, const Verifier *v, const char *password,
                int64_t now, Ticket *out)
{
    if (!out) return BAD_INPUT;
    *out=(Ticket){0};
    int rc=admin_confirm(a,v,password,now);
    return rc ? rc : begin(a,now,out);
}

/* All have the same length, and no seal of one use fits the other. */
static const char staying[]="Kahaf stay signed in 1",watching[]="Kahaf only watching  1",
    chatting[]="Kahaf Telegram bot   1";
_Static_assert(sizeof staying==sizeof watching && sizeof staying==sizeof chatting,"one buffer for all");

static bool seal(const Verifier *v, const char use[sizeof staying], const Stay *s, unsigned char out[32])
{
    unsigned char text[sizeof staying+sizeof s->until+sizeof s->nonce];
    unsigned size=0;
    memcpy(text,use,sizeof staying);
    memcpy(text+sizeof staying,s->until,sizeof s->until);
    memcpy(text+sizeof staying+sizeof s->until,s->nonce,sizeof s->nonce);
    return HMAC(EVP_sha256(),v->digest,sizeof v->digest,text,sizeof text,out,&size) && size==32;
}

static int issue(const Verifier *v, const char use[sizeof staying], int64_t life, int64_t wall, Stay *out)
{
    if (!v || !out || wall<0 || wall>INT64_MAX-life) return BAD_INPUT;
    Stay s;
    uint64_t until=(uint64_t)(wall+life);
    for (int i=7;i>=0;i--,until>>=8) s.until[i]=(unsigned char)until;
    int rc=RAND_bytes(s.nonce,sizeof s.nonce)==1 && seal(v,use,&s,s.seal) ? OK : AUTH_ERROR;
    if (!rc) *out=s;
    OPENSSL_cleanse(&s,sizeof s);
    return rc;
}

static int check(const Verifier *v, const char use[sizeof staying], int64_t life, int64_t wall, const Stay *s)
{
    if (!v || !s || wall<0 || wall>INT64_MAX-life) return FORBIDDEN;
    unsigned char right[32];
    if (!seal(v,use,s,right)) return AUTH_ERROR;
    int bad=CRYPTO_memcmp(right,s->seal,sizeof right);
    OPENSSL_cleanse(right,sizeof right);
    uint64_t until=0;
    for (int i=0;i<8;i++) until=until<<8|s->until[i];
    return bad || until<=(uint64_t)wall || until>(uint64_t)(wall+life) ? FORBIDDEN : OK;
}

int admin_stay(const Verifier *v, int64_t wall, Stay *out) { return issue(v,staying,STAY,wall,out); }
int admin_watch(const Verifier *v, int64_t wall, Stay *out) { return issue(v,watching,WATCH,wall,out); }
int admin_watching(const Verifier *v, const Stay *s, int64_t wall) { return check(v,watching,WATCH,wall,s); }

int admin_bot(const Verifier *v, int64_t wall, Stay *out) { return issue(v,chatting,BOT,wall,out); }
int admin_bot_check(const Verifier *v, const Stay *s, int64_t wall) { return check(v,chatting,BOT,wall,s); }

int admin_bot_open(Admin *a, const Verifier *v, const Stay *s, int64_t now, int64_t wall, Ticket *out)
{
    if (!out) return BAD_INPUT;
    *out=(Ticket){0};
    if (!a || !tick(a,now)) return FORBIDDEN;
    int rc=check(v,chatting,BOT,wall,s);
    return rc ? rc : begin(a,now,out);
}

/* Guessing 256 bits is hopeless, so this neither counts as a wrong password
 * nor waits for the pause after some. */
int admin_resume(Admin *a, const Verifier *v, const Stay *s, int64_t now,
                 int64_t wall, Ticket *out)
{
    if (!out) return BAD_INPUT;
    *out=(Ticket){0};
    if (!a || !tick(a,now)) return FORBIDDEN;
    int rc=check(v,staying,STAY,wall,s);
    if (rc) return rc;
    return begin(a,now,out);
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
