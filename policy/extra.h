#ifndef KAHAF_EXTRA_H
#define KAHAF_EXTRA_H
#include "../backend/admin.h"
#include "../backend/storage.h"
#include "foreign.h"
#include <stddef.h>

/* What the owner writes beside the accounts, for the signed-in owner. Every
 * request: version, operation, ticket (64), body.
 *
 * CARD_READ  the customer after whom to go on (8). Reply: zero, rows, 1 if
 *            there are more, then rows of customer, change (8 each), day (4),
 *            connection (1), the lengths of group, area, access point (1 each)
 *            and note (2), and these texts. The rest is zero.
 * TEXT_SAVE  offset (2), 1 with the last part, up to TEXT_PART bytes. The first
 *            byte of the whole text tells what it is:
 *            1 a card: customer, last known change (8 each), connection and the
 *              lengths and texts as above;
 *            2 other details of a payment: customer, entry, last known change (8
 *              each), day (4), method, length of the reference, of the reason (1
 *              each), both texts. The amount and the balance never change here.
 *            3 the owner's name of a device: MAC (6), up to LABEL_BYTES of
 *              text. No text takes the name away.
 *            Reply: zero, 1 saved or 2 changed in the meantime.
 * CONFLICTS  1 reads, 2 forgets. Reply: zero, rows, then CONFLICT_MAX rows of
 *            kind, connection, MAC (6), IPv4 address, first and last time (8
 *            each), how often (4), port (16).
 * BOOK       first and last day (4 each), customer or 0 (8), what (1: 0
 *            payments, 1 every entry, 2 profiles and devices), then the day (4),
 *            customer and entry (8 each) after which to go on, newest first, or
 *            zeros. Reply: zero, rows, 1 if there are more, then rows, for 0 and
 *            1 of customer, entry (8 each), day it was written, day of the
 *            payment (4 each), operation, 1 if taken back, method, months (1
 *            each), amount, credit, fee (8 each), end (4), change of the details
 *            (8), last day with internet of a customer who pays next month or 0
 *            (4), length and text of the reference; for 2 of customer, version (8
 *            each), day (4), action (1), old and new MAC (12 each). */
enum { CARD_READ=106, TEXT_SAVE, CONFLICTS, BOOK, TEXT_PART=110, EXTRA_REPLY=1611, BOOK_REPLY=3855,
       CARD_SHORT=48, LABEL_BYTES=32, CARD_AREA=96, CARD_NOTE=480, TEXT_MOST=1+8+8+1+3+2+2*CARD_SHORT+CARD_AREA+CARD_NOTE,
       CONFLICT_MAX=32, CONFLICT_ROW=52, CONFLICTS_REPLY=2+CONFLICT_MAX*CONFLICT_ROW };
typedef struct { size_t used; int64_t started; unsigned char data[TEXT_MOST]; } TextDraft;

/* The cards of accounts that are closed. */
int extra_sweep(sqlite3 *db);
/* What customers with a plan pay in a month, as it was on that day. */
int extra_expected(sqlite3 *db,int day,int64_t *fees,int *accounts);
/* The owner's name of a device goes before the one it gives itself. */
void label_read(sqlite3 *db,const char mac[13],char name[LABEL_BYTES]);
size_t extra_request(TextDraft *draft,Admin *admin,sqlite3 *db,const unsigned char *in,size_t n,unsigned char *out,
                     int64_t now,int today,bool room);

/* Other routers on the customer network, over weeks. ForeignState forgets them
 * with a restart. Kept in the state directory and written at most when a new
 * one appears, comes back, or half an hour later. */
typedef struct {
    int64_t first,last;
    uint32_t times;
    unsigned char kind,via,mac[6],address[4];
    char port[FOREIGN_PORT+1];
} Conflict;
typedef struct { bool loaded; int64_t polled,saved; size_t count; Conflict rows[CONFLICT_MAX]; } ConflictLog;
void conflicts_note(ConflictLog *log,const ForeignState *state,int64_t boot,int64_t wall);
size_t conflicts_request(ConflictLog *log,Admin *admin,const unsigned char *in,size_t n,unsigned char *out,int64_t now,bool room);
#endif
