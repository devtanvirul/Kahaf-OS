#ifndef KAHAF_PAYMENT_H
#define KAHAF_PAYMENT_H
#include "../backend/admin.h"
#include "payment_note.h"

/* A single pending approval per authenticated writer. The caller owns this
 * memory, obtains trusted clocks and wipes pending state on session changes. */
enum { PAYMENT_TOKEN=16 };
typedef struct {
    Ticket ticket;
    unsigned char token[PAYMENT_TOKEN];
    int64_t deadline;
    Profile profile;
    PaymentNote note;
    Entry entry;
} PaymentReview;

void payment_clear(PaymentReview *review);
int payment_prepare(PaymentReview *review, Admin *admin, const Ticket *ticket,
                    sqlite3 *db, int64_t now, int today, sqlite3_int64 owner,
                    uint64_t expected, enum Operation op, int64_t amount,
                    enum Basis basis);
/* of: the day whose bill was paid, if that is an earlier one, or 0. */
int payment_prepare_of(PaymentReview *review, Admin *admin, const Ticket *ticket,
                       sqlite3 *db, int64_t now, int today, int of, sqlite3_int64 owner,
                       uint64_t expected, enum Operation op, int64_t amount,
                       enum Basis basis);
int payment_confirm(PaymentReview *review, Admin *admin, const Ticket *ticket,
                    sqlite3 *db, int64_t now, int today, sqlite3_int64 owner,
                    const unsigned char token[PAYMENT_TOKEN], Entry *out, bool *duplicate);
#endif
