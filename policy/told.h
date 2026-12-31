#ifndef KAHAF_TOLD_H
#define KAHAF_TOLD_H
#include "../backend/admin.h"
#include "claims.h"
#include "payqr.h"
#include <stddef.h>

/* The payment QR and the customers who say that they paid, for the signed-in
 * owner. Every request: version, operation, ticket (64), body.
 *
 * QR_READ    1. Reply: zero, the settings as in payqr.h, zeros up to QR_REPLY.
 * QR_SAVE    offset (2), 1 with the last part, up to QR_PART bytes. The parts
 *            come in order and only the last one changes anything.
 * TOLD_LIST  the customer after whom to go on (8). Reply: zero, rows, 1 if there
 *            are more, day (4), TOLD_ROWS rows: customer, revision, time (8
 *            each), day of the claim (4), amount (4), bill of that day (8),
 *            1 in the grace period and 2 more if the owner lets the customer
 *            pay next month, refusals of today, name in the records
 *            (128), name as written (120), last digits (4), method (1),
 *            transaction ID (24). 4 more beside the grace period if another
 *            claim or a saved payment has the same transaction ID.
 * TOLD_REFUSE customer, revision, time (8 each). Reply: zero, 1 if it is refused
 *            now and 2 if it was settled in the meantime.
 *
 * A payment goes the usual way, through its review. */
enum { QR_READ=82, QR_SAVE, TOLD_LIST, TOLD_REFUSE, QR_REPLY=1611, QR_PART=110, TOLD_ROWS=5, TOLD_ROW=294+1+CLAIM_TX,
       TOLD_REPLY=7+TOLD_ROWS*TOLD_ROW };
typedef struct { size_t used; int64_t started; unsigned char data[PAYQR_BYTES]; } QrDraft;
/* room: false if the disk is too full to write. today is in Dhaka. */
size_t told_request(QrDraft *draft,Admin *admin,sqlite3 *db,const unsigned char *in,size_t n,unsigned char *out,
                    int64_t now,int today,bool room);
/* How many claims wait, 0 if they cannot be read, and the time of the newest. */
unsigned told_count(sqlite3 *db,int64_t *newest);
/* The day of the bill that this customer paid when they said so, or 0. The bill
 * grows every day in the grace period, and a late answer of the owner must not
 * make a full payment too small. */
int told_day(sqlite3_int64 owner,int64_t revision,int64_t amount,int today);
#endif
