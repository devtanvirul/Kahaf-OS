#include "customer_review.h"
#include "payment_note.h"
#include <limits.h>
#include <openssl/crypto.h>
#include <openssl/rand.h>
#include <string.h>

void customer_clear(CustomerReview *review)
{
    OPENSSL_cleanse(review,sizeof *review);
}

static int allocate(sqlite3 *db,bool device,sqlite3_int64 *id)
{
    sqlite3_stmt *q=NULL;
    if (sqlite3_prepare_v2(db,device ? "SELECT coalesce(max(id),0) FROM device" :
                           "SELECT coalesce(max(id),0) FROM ledger",-1,&q,NULL))
        return DB_ERROR;
    int rc=DB_ERROR;
    if (sqlite3_step(q)==SQLITE_ROW) {
        sqlite3_int64 max=sqlite3_column_int64(q,0);
        if (max>=0 && max<INT64_MAX) {
            *id=max+1;
            rc=OK;
        } else rc=RANGE_ERROR;
    }
    return sqlite3_finalize(q) ? DB_ERROR : rc;
}

int customer_prepare(CustomerReview *review,Admin *admin,const Ticket *ticket,sqlite3 *db,
                     int64_t now,int today,const Profile *input,int fee,int end,int grace)
{
    if (!review || !input || !db) return BAD_INPUT;
    if (!admin_authorized(admin,ticket,now)) return FORBIDDEN;
    customer_clear(review);
    if (input->id<0 || input->version<0 || input->cap<0 || input->cap>999 ||
        !memchr(input->name,0,sizeof input->name) || !memchr(input->phone,0,sizeof input->phone) ||
        !input->name[strspn(input->name," ")] || strlen(input->phone)>24 ||
        strspn(input->phone,"+0123456789 -().")!=strlen(input->phone)) return BAD_INPUT;
    if (!panel_text(input->name,sizeof input->name,50)) return BAD_INPUT;
    Profile p=*input;
    p.cap=input->cap ? input->cap : INT_MAX;
    Plan plan={0};
    int rc;
    if (!p.id) {
        if (p.version || fee<0 || fee>999999 || end<20000101 || end>21991231 ||
            grace< -1 || grace>9999 || (!fee && grace!=5)) return BAD_INPUT;
        plan=(Plan){end,end%100,grace,fee,0,false,false};
        if (billing_state(&plan,today)==INVALID) return BAD_INPUT;
        rc=allocate(db,false,&p.id);
        if (rc) return rc;
        p.request=1;
    } else {
        if (fee || end || grace) return BAD_INPUT;
        Profile current;
        rc=registry_profile(db,p.id,&current);
        if (rc) return rc;
        if (current.version!=p.version) return STALE;
        if (p.cap<current.count) return DEVICE_LIMIT;
        if (current.request==INT64_MAX || current.version==INT64_MAX) return RANGE_ERROR;
        p.request=current.request+1;
    }
    if (RAND_bytes(review->token,sizeof review->token)!=1) {
        customer_clear(review);
        return AUTH_ERROR;
    }
    review->ticket=*ticket;
    review->deadline=now+60;
    review->profile=p;
    review->plan=plan;
    review->day=today;
    review->change=input->id ? EDIT : ENROLL;
    return OK;
}

int device_prepare(CustomerReview *review,Admin *admin,const Ticket *ticket,sqlite3 *db,
                   int64_t now,int today,sqlite3_int64 owner,sqlite3_int64 version,
                   sqlite3_int64 device,const char *previous,const char *next)
{
    if (!review || !db || !previous || !next) return BAD_INPUT;
    if (!admin_authorized(admin,ticket,now)) return FORBIDDEN;
    customer_clear(review);
    if (owner<=0 || device<0 || (device==0 && (*previous || !*next))) return BAD_INPUT;
    Profile p;
    int rc=registry_profile(db,owner,&p);
    if (rc) return rc;
    if (p.version!=version) return STALE;
    if (p.request==INT64_MAX || version==INT64_MAX) return RANGE_ERROR;
    if (device) {
        Binding old;
        rc=registry_next_device(db,owner,device-1,&old);
        if (rc) return rc;
        if (old.id!=device || strcmp(old.mac,previous)) return STALE;
        review->binding.id=device;
    } else {
        if (p.count>=p.cap) return DEVICE_LIMIT;
        rc=allocate(db,true,&review->binding.id);
        if (rc) return rc;
    }
    if (*next) {
        if (!registry_mac(next,review->binding.mac)) return BAD_INPUT;
        sqlite3_stmt *q=NULL;
        if (sqlite3_prepare_v2(db,"SELECT 1 FROM device WHERE mac=?",-1,&q,NULL)) return DB_ERROR;
        int step=sqlite3_bind_text(q,1,review->binding.mac,-1,SQLITE_STATIC) ? -1 : sqlite3_step(q);
        if (sqlite3_finalize(q) || (step!=SQLITE_ROW && step!=SQLITE_DONE)) return DB_ERROR;
        if (step==SQLITE_ROW) return EXISTS;
    }
    if (RAND_bytes(review->token,sizeof review->token)!=1) {
        customer_clear(review);
        return AUTH_ERROR;
    }
    review->ticket=*ticket;
    review->deadline=now+60;
    review->day=today;
    review->profile=p;
    review->profile.request++;
    review->change=!device ? ATTACH : *next ? REPLACE_MAC : DETACH;
    return OK;
}

int customer_confirm(CustomerReview *review,Admin *admin,const Ticket *ticket,sqlite3 *db,
                     int64_t now,int today,sqlite3_int64 owner,const unsigned char token[16])
{
    if (!review || !db || !token) return BAD_INPUT;
    if (!admin_authorized(admin,ticket,now) || !review->deadline || now>=review->deadline ||
        owner!=review->profile.id || CRYPTO_memcmp(&review->ticket,ticket,sizeof *ticket) ||
        CRYPTO_memcmp(token,review->token,16)) return FORBIDDEN;
    const Profile *p=&review->profile;
    ChangeSet change={.change=review->change,.customer=owner,
        .device=review->binding.id,.mac=review->binding.mac,
        .expected=p->version,.request=p->request,.day=today,.name=p->name,
        .phone=p->phone,.cap=p->cap,.plan=review->plan};
    int rc=today==review->day ? registry_change(db,&change) : STALE;
    customer_clear(review);
    return rc;
}
