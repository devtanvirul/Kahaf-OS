#include "payment.h"
#include <openssl/crypto.h>
#include <openssl/rand.h>

void payment_clear(PaymentReview *review)
{
    if (review) OPENSSL_cleanse(review,sizeof *review);
}

int payment_prepare(PaymentReview *review, Admin *admin, const Ticket *ticket,
                    sqlite3 *db, int64_t now, int today, sqlite3_int64 owner,
                    uint64_t expected, enum Operation op, int64_t amount,
                    enum Basis basis)
{
    return payment_prepare_of(review,admin,ticket,db,now,today,0,owner,expected,op,amount,basis);
}

int payment_prepare_of(PaymentReview *review, Admin *admin, const Ticket *ticket,
                       sqlite3 *db, int64_t now, int today, int of, sqlite3_int64 owner,
                       uint64_t expected, enum Operation op, int64_t amount,
                       enum Basis basis)
{
    if (!review || !ticket || now<0 || now>INT64_MAX-60) return BAD_INPUT;
    Entry current;
    int rc=admin_billing_entry(admin,ticket,now,db,owner,0,&current);
    if (rc==FORBIDDEN) return rc;
    payment_clear(review);
    if (rc) return rc;
    if (expected!=current.account.revision) return STALE;
    if (sqlite3_db_readonly(db,"main")!=0) return DB_ERROR;
    Profile profile;
    rc=registry_profile(db,owner,&profile);
    if (rc) return rc;
    current.account.cut=of;
    rc=store_preview(db,&current.account,today,op,amount,basis,&review->entry);
    if (rc) return rc;
    if (RAND_bytes(review->token,PAYMENT_TOKEN)!=1) {
        payment_clear(review);
        return AUTH_ERROR;
    }
    review->profile=profile;
    review->ticket=*ticket;
    review->deadline=now+60;
    return OK;
}

int payment_confirm(PaymentReview *review, Admin *admin, const Ticket *ticket,
                    sqlite3 *db, int64_t now, int today, sqlite3_int64 owner,
                    const unsigned char token[PAYMENT_TOKEN], Entry *out, bool *duplicate)
{
    if (!review || !ticket || !token || !out || !duplicate) return BAD_INPUT;
    Entry current;
    int rc=admin_billing_entry(admin,ticket,now,db,owner,0,&current);
    if (rc) return rc;
    if (!review->deadline || now>=review->deadline ||
        (uint64_t)owner!=review->entry.account.id ||
        CRYPTO_memcmp(ticket,&review->ticket,sizeof *ticket) ||
        CRYPTO_memcmp(token,review->token,PAYMENT_TOKEN)) return FORBIDDEN;
    Entry pending=review->entry;
    uint64_t version=review->profile.version;
    PaymentNote note=review->note;
    payment_clear(review);
    rc=store_confirm_with(db,&pending,version,today,out,duplicate,note.method ? note_save : NULL,&note);
    OPENSSL_cleanse(&note,sizeof note);
    return rc;
}
