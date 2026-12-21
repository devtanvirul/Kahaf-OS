#ifndef KAHAF_CUSTOMER_REVIEW_H
#define KAHAF_CUSTOMER_REVIEW_H
#include "../backend/admin.h"

typedef struct {
    Ticket ticket;
    unsigned char token[16];
    int64_t deadline;
    Profile profile;
    Plan plan;
    int day;
    bool create;
} CustomerReview;

void customer_clear(CustomerReview *review);
int customer_prepare(CustomerReview *review,Admin *admin,const Ticket *ticket,sqlite3 *db,
                     int64_t now,int today,const Profile *input,int fee,int end,int grace);
int customer_confirm(CustomerReview *review,Admin *admin,const Ticket *ticket,sqlite3 *db,
                     int64_t now,int today,sqlite3_int64 owner,const unsigned char token[16]);
#endif
