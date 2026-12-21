#include "../../policy/customer_review.h"
#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

int main(int argc,char **argv)
{
    assert(argc==2);
    sqlite3 *db=NULL;
    assert(!store_open(argv[1],true,&db) && !registry_upgrade(db));
    Admin a={0};
    Ticket ticket={0};
    Verifier v;
    CustomerReview r={0};
    const char *pw="isolated profile tests";
    assert(!admin_provision(pw,&v));
    Profile p={.name="গ্রাহক, এক",.phone="+880 1700"};
    const int day=20260228;
    assert(customer_prepare(&r,&a,&ticket,db,1,day,&p,500,day,5)==FORBIDDEN);
    assert(!admin_login(&a,&v,pw,2,&ticket));
    assert(customer_prepare(&r,&a,&ticket,db,3,day,&p,500,20260229,5)==BAD_INPUT);
    assert(customer_prepare(&r,&a,&ticket,db,3,day,&p,0,day,7)==BAD_INPUT);
    assert(!customer_prepare(&r,&a,&ticket,db,3,day,&p,500,day,-1));
    assert(r.profile.id==1 && r.profile.cap==INT_MAX);
    Profile found;
    assert(registry_profile(db,1,&found)==MISSING);
    assert(customer_confirm(&r,&a,&ticket,db,63,day,1,r.token)==FORBIDDEN);
    assert(!customer_prepare(&r,&a,&ticket,db,64,day,&p,500,day,-1));
    assert(customer_confirm(&r,&a,&ticket,db,65,day,2,r.token)==FORBIDDEN);
    Ticket bad=ticket;
    bad.csrf[31]^=1;
    assert(customer_confirm(&r,&a,&bad,db,65,day,1,r.token)==FORBIDDEN);
    assert(!customer_confirm(&r,&a,&ticket,db,65,day,1,r.token));
    assert(customer_confirm(&r,&a,&ticket,db,65,day,1,r.token)==FORBIDDEN);
    Entry e;
    assert(!store_latest(db,1,&e) && !e.account.plan.credit && e.account.plan.grace==-1);
    assert(!registry_profile(db,1,&p) && !strcmp(p.name,"গ্রাহক, এক"));
    p.cap=1;
    strcpy(p.name,"Changed");
    assert(!customer_prepare(&r,&a,&ticket,db,66,day,&p,0,0,0));
    ChangeSet attach={.change=ATTACH,.customer=1,.expected=1,.request=2,.device=5,
                      .day=day,.mac="02AB00000005"};
    assert(!registry_change(db,&attach));
    assert(customer_confirm(&r,&a,&ticket,db,67,day,1,r.token)==REPLAY);
    assert(customer_prepare(&r,&a,&ticket,db,67,day,&p,0,0,0)==STALE);
    p.version=2;
    assert(!customer_prepare(&r,&a,&ticket,db,67,day,&p,0,0,0));
    assert(!customer_confirm(&r,&a,&ticket,db,68,day,1,r.token));
    assert(!registry_profile(db,1,&found) && found.cap==1 && !strcmp(found.name,"Changed"));
    assert(!store_latest(db,1,&e) && !e.account.revision && e.account.plan.fee==500);
    assert(!sqlite3_close(db));
    puts("PASS reviewed enrollment, Bengali name, cap, expiry, CSRF, conflict and unchanged plan");
}
