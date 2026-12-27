#ifndef KAHAF_BILLING_H
#define KAHAF_BILLING_H
#include <stdint.h>
#include <stdbool.h>

/* Dates: YYYYMMDD, local calendar. Money: whole taka. */
typedef struct {
    int end, anchor, grace;
    int64_t fee, credit;
    bool blocked, forced;
} Plan;

typedef struct {
    Plan plan;
    uint64_t id, revision, last_request;
    int last_day; /* zero only before first operation */
    int cut; /* The day the owner switched the internet off by hand, or 0. Not stored in a row of its own. */
} Account;

typedef struct {
    Account before, after;
    int64_t amount;
    int months;
} Receipt;

/* DAILY charges the days used since the plan ended first, and buys months from
 * today with the rest. AUTO gives those days away. In the ledger both are 0. */
enum Basis { AUTO, PAID_END, DAILY };
enum State { INVALID, BLOCKED, EXPIRED, FREE, ACTIVE, GRACE };
enum Result { OK, BAD_INPUT, RANGE_ERROR, REPLAY, STALE, CLOCK_BACK };

/* 0 unlimited, -1 invalid or beyond year 9999. */
int billing_grace_end(const Plan *plan);
/* Full days from one valid date to another. */
int billing_days(int from,int to);
enum State billing_state(const Plan *plan, int today);
enum Result billing_amount(const Plan *plan, int months, int64_t *amount);
enum Result billing_quote(const Plan *plan, int today, int64_t amount,
                          enum Basis basis, Plan *next, int *months);
/* Days with internet since the plan ended: at most the grace period, and none
 * after the owner switched it off. A day costs a thirtieth of the monthly fee,
 * and the sum is rounded to whole taka. */
int billing_overdue(const Account *a, int today);
enum Result billing_charge(const Account *a, int today, int64_t *charge);
/* The same two questions as above, with those days on the bill. */
enum Result billing_total(const Account *a, int today, int months, int64_t *amount);
enum Result billing_daily(const Account *a, int today, int64_t amount, Plan *next, int *months);
enum Result billing_pay(Account *a, uint64_t request, int today, int64_t amount,
                        enum Basis basis, Receipt *out);
enum Result billing_undo(Account *a, uint64_t request, int today, const Receipt *old);
enum Result billing_correct(Account *a, uint64_t request, int today,
                            const Receipt *old, int64_t amount,
                            enum Basis basis, Receipt *out);
#endif
