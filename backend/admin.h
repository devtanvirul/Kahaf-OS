#ifndef KAHAF_ADMIN_H
#define KAHAF_ADMIN_H
#include "registry.h"

/* Private, single-worker host API. Never send verifier or session state to a client. */
typedef struct { unsigned char salt[16], digest[32]; } Verifier;
typedef struct { unsigned char session[32], csrf[32]; } Ticket;
/* Opens a new session on one device without the password, until a date in
 * seconds of the wall clock. The seal depends on the verifier, so a new
 * password ends every one of them, and nothing has to be stored here. */
typedef struct { unsigned char until[8], nonce[16], seal[32]; } Stay;
typedef struct {
    Ticket live;
    int64_t last, expires, limit, retry;
    unsigned failures, pauses;
} Admin;
typedef struct { Profile profile; Account account; } CustomerView;
enum { PASSWORD_LEAST=6 };
enum { FORBIDDEN=-5, THROTTLED=-6, AUTH_ERROR=-7 };

int admin_provision(const char *password, Verifier *out);
/* The password alone, with the same pauses after wrong ones. Opens no session. */
int admin_confirm(Admin *admin, const Verifier *verifier, const char *password, int64_t now);
int admin_login(Admin *admin, const Verifier *verifier, const char *password,
                int64_t now, Ticket *out);
/* The caller has checked the wall clock and, for admin_stay, the session. */
int admin_stay(const Verifier *verifier, int64_t wall, Stay *out);
int admin_resume(Admin *admin, const Verifier *verifier, const Stay *stay,
                 int64_t now, int64_t wall, Ticket *out);
/* The same kind of key with another seal. It opens no session. Its holder may
 * only ask policy/watch.c for a few numbers, so an app can notify the owner. */
int admin_watch(const Verifier *verifier, int64_t wall, Stay *out);
int admin_watching(const Verifier *verifier, const Stay *key, int64_t wall);
/* The key of the owner's Telegram bot, a third seal. It opens the session of the
 * bot and no other, and like the others it ends with a new password. */
int admin_bot(const Verifier *verifier, int64_t wall, Stay *out);
int admin_bot_check(const Verifier *verifier, const Stay *key, int64_t wall);
int admin_bot_open(Admin *bot, const Verifier *verifier, const Stay *key,
                   int64_t now, int64_t wall, Ticket *out);
/* For what the page asks by itself: it does not postpone the end. */
bool admin_valid(Admin *a, const Ticket *t, int64_t now);
bool admin_authorized(Admin *a, const Ticket *t, int64_t now);
int admin_logout(Admin *admin, const Ticket *ticket, int64_t now);
int admin_next_customer(Admin *admin, const Ticket *ticket, int64_t now,
                        sqlite3 *db, sqlite3_int64 after, CustomerView *out);
int admin_billing_entry(Admin *a, const Ticket *t, int64_t now, sqlite3 *db,
                        sqlite3_int64 owner, sqlite3_int64 before, Entry *out);
int admin_next_device(Admin *admin, const Ticket *ticket, int64_t now,
                      sqlite3 *db, sqlite3_int64 owner, sqlite3_int64 after, Binding *out);
#endif
