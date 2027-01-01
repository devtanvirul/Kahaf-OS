#ifndef KAHAF_CUSTOMER_REVIEW_H
#define KAHAF_CUSTOMER_REVIEW_H
#include "../backend/admin.h"
#include "rates.h"

typedef struct {
    Ticket ticket;
    unsigned char token[16];
    int64_t deadline;
    Profile profile;
    Plan plan;
    int day;
    enum Change change;
    Binding binding;
    bool plan_edit,postpone,rate_edit;
    Rates rates;
    uint64_t revision;
} CustomerReview;

void customer_clear(CustomerReview *review);
int customer_prepare(CustomerReview *review,Admin *admin,const Ticket *ticket,sqlite3 *db,
                     int64_t now,int today,const Profile *input,int fee,int end,int grace);
int device_prepare(CustomerReview *review,Admin *admin,const Ticket *ticket,sqlite3 *db,
                   int64_t now,int today,sqlite3_int64 owner,sqlite3_int64 version,
                   sqlite3_int64 device,const char *previous,const char *next);
int plan_prepare(CustomerReview *review,Admin *admin,const Ticket *ticket,sqlite3 *db,
                 int64_t now,int today,sqlite3_int64 owner,sqlite3_int64 version,
                 uint64_t revision,Plan plan);
/* "Pay next month", see backend/billing.h. until is the last day with internet,
 * yesterday to end it now, or 0 for the usual grace days. */
enum { POSTPONE_MOST=366 };
int postpone_prepare(CustomerReview *review,Admin *admin,const Ticket *ticket,sqlite3 *db,
                     int64_t now,int today,sqlite3_int64 owner,uint64_t revision,int until,bool skip);
int rates_prepare(CustomerReview *review,Admin *admin,const Ticket *ticket,sqlite3 *db,
                  int64_t now,sqlite3_int64 owner,sqlite3_int64 version,Rates rates);
int customer_confirm(CustomerReview *review,Admin *admin,const Ticket *ticket,sqlite3 *db,
                     int64_t now,int today,sqlite3_int64 owner,const unsigned char token[16]);
#endif
