#ifndef KAHAF_ADMIN_H
#define KAHAF_ADMIN_H
#include "registry.h"

/* Private, single-worker host API. Never send verifier or session state to a client. */
typedef struct { unsigned char salt[16], digest[32]; } Verifier;
typedef struct { unsigned char session[32], csrf[32]; } Ticket;
typedef struct {
    Ticket live;
    int64_t last, expires, limit, retry;
    unsigned failures, pauses;
} Admin;
typedef struct { Profile profile; Account account; } CustomerView;
enum { PASSWORD_LEAST=6 };
enum { FORBIDDEN=-5, THROTTLED=-6, AUTH_ERROR=-7 };

int admin_provision(const char *password, Verifier *out);
int admin_login(Admin *admin, const Verifier *verifier, const char *password,
                int64_t now, Ticket *out);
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
