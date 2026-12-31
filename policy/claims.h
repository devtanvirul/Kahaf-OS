#ifndef KAHAF_CLAIMS_H
#define KAHAF_CLAIMS_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Customers who pressed "I have sent the money". A claim is a question to the
 * owner and never a payment: it changes no account and opens nothing. It names
 * the revision of the account it was made for, so every later payment or change
 * of the plan settles it by itself. One row for each customer. */
enum { CLAIMS_MAX=512, CLAIM_NAME=120, CLAIM_LETTERS=40, CLAIM_REFUSALS=3, CLAIM_DAYS=30, CLAIM_MOST=9999999, CLAIM_TX=24 };
enum ClaimState { CLAIM_WAITS=1, CLAIM_REFUSED };
typedef struct {
    int64_t owner,revision,amount,at; /* at: Unix time */
    int day;                          /* the day in Dhaka, whose bill was shown */
    enum ClaimState state;
    int refusals,refused;             /* how often on this day */
    char name[CLAIM_NAME+1],last[5];  /* as the customer wrote them */
    int method;                       /* as in payment_note.h, 0 if the customer did not say */
    char tx[CLAIM_TX+1];              /* transaction ID in capitals, or empty */
} Claim;

/* The current directory is the state directory. */
bool claim_valid(const Claim *claim);
/* MISSING without one. A file that cannot be used counts as empty. */
int claim_read(int64_t owner,Claim *out);
bool claim_open(const Claim *claim,int64_t revision);
bool claim_spent(const Claim *claim,int day); /* no further one on this day */
/* These two need store_guard. An open claim is kept: EXISTS. RANGE_ERROR once spent. */
int claim_add(const Claim *claim);
int claim_refuse(int64_t owner,int64_t revision,int64_t at,int day);
/* The next row after this owner, in order of the owner. MISSING at the end. */
int claim_next(int64_t after,Claim *out);
#endif
