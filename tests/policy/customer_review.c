#include "../../policy/customer_review.h"
#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

/* "Pay next month" through the same approval as an edited plan. */
static void later(sqlite3 *db,CustomerReview *r,Admin *a,const Ticket *t,int64_t now)
{
    ChangeSet c={.customer=2,.request=1,.day=20261225,.change=ENROLL,.cap=1,.name="Later",.phone="",
        .plan={20261225,25,5,500,0,false,false}};
    assert(!registry_change(db,&c));
    Entry e;
    Profile p;
    assert(!registry_profile(db,2,&p));
    assert(postpone_prepare(r,a,&(Ticket){0},db,now,20261228,2,0,20270205,false)==FORBIDDEN);
    assert(postpone_prepare(r,a,t,db,now,20261225,2,0,20270205,false)==BAD_INPUT);  /* Still paid. */
    assert(postpone_prepare(r,a,t,db,now,20261228,2,1,20270205,false)==STALE);
    assert(postpone_prepare(r,a,t,db,now,20261228,2,0,20261226,false)==BAD_INPUT);  /* Longer ago than yesterday. */
    assert(postpone_prepare(r,a,t,db,now,20261228,2,0,20271230,false)==BAD_INPUT);  /* More than a year. */
    assert(postpone_prepare(r,a,t,db,now,20261228,2,0,0,false)==BAD_INPUT);         /* Nothing to take back. */
    assert(postpone_prepare(r,a,t,db,now,20270110,2,0,20270109,false)==BAD_INPUT);  /* Off already. */
    assert(!postpone_prepare(r,a,t,db,now,20261228,2,0,20270205,false));
    assert(!customer_confirm(r,a,t,db,now,20261228,2,r->token));
    assert(!store_latest(db,2,&e) && e.op==POLICY && e.account.revision==1 && e.account.plan.end==20261225);
    assert(billing_grace_end(&e.account.plan)==20270205 && billing_usual(&e.account.plan)==5);
    assert(postpone_prepare(r,a,t,db,now,20261228,2,1,20270205,false)==BAD_INPUT);  /* The same day again. */
    /* An edited fee or edited grace days keep the promised day, another end takes it away. */
    Plan plan=e.account.plan;
    plan.grace=5;
    assert(plan_prepare(r,a,t,db,now,20261228,2,p.version,1,plan)==BAD_INPUT);
    plan.grace=7;
    assert(!plan_prepare(r,a,t,db,now,20261228,2,p.version,1,plan) && billing_usual(&r->plan)==7 &&
        billing_grace_end(&r->plan)==20270205);
    plan.end=20270125;
    assert(!plan_prepare(r,a,t,db,now,20261228,2,p.version,1,plan) && r->plan.grace==7);
    /* A payment in between makes the approval stale. */
    assert(!postpone_prepare(r,a,t,db,now,20270126,2,1,20270210,false));
    assert(!store_apply(db,2,1,2,20270126,PAY,500,DAILY,&e) && e.months==1 && billing_promised(&e.account.plan));
    assert(customer_confirm(r,a,t,db,now,20270126,2,r->token)==STALE);
    /* Off now, on again on a later day without paying for the days between, and back. */
    assert(!postpone_prepare(r,a,t,db,now,20270130,2,2,20270129,false) && !customer_confirm(r,a,t,db,now,20270130,2,r->token));
    assert(!store_latest(db,2,&e) && billing_state(&e.account.plan,20270130)==EXPIRED);
    assert(!postpone_prepare(r,a,t,db,now,20270204,2,3,20270210,true) && !customer_confirm(r,a,t,db,now,20270204,2,r->token));
    assert(!store_latest(db,2,&e) && e.account.plan.end==20270130 && e.account.plan.anchor==30 &&
        billing_state(&e.account.plan,20270210)==GRACE);
    assert(!postpone_prepare(r,a,t,db,now,20270204,2,4,0,false) && !customer_confirm(r,a,t,db,now,20270204,2,r->token));
    assert(!store_latest(db,2,&e) && e.account.plan.grace==5);
    /* Switched off by hand counts as a day without internet, and a promise turns it on. */
    assert(!store_policy(db,2,5,6,20270204,false,true));
    assert(!postpone_prepare(r,a,t,db,now,20270207,2,6,20270215,false) && !customer_confirm(r,a,t,db,now,20270207,2,r->token));
    assert(!store_latest(db,2,&e) && !e.account.plan.forced && billing_state(&e.account.plan,20270207)==GRACE);
    /* Credit worth a month clears the oldest one, and is spent by that. */
    Journal extra={.id=2,.version=p.version,.rev=(int64_t)e.account.revision,.day=20270207,.kind=1,.amount=700,.memo="test"};
    assert(!store_journal(db,&extra,false) && !store_journal(db,&extra,true) && !store_latest(db,2,&e));
    Plan had=e.account.plan;
    assert(had.credit==700 && !postpone_prepare(r,a,t,db,now,20270320,2,e.account.revision,20270325,false));
    assert(!customer_confirm(r,a,t,db,now,20270320,2,r->token) && !store_latest(db,2,&e));
    assert(e.account.plan.credit==200 && e.account.plan.end>had.end && e.account.plan.anchor==had.anchor &&
        billing_grace_end(&e.account.plan)==20270325);
    puts("PASS pay next month: limits, approval, plan edit, partial payment, off, on again and back");
}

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
    Binding b;
    const char *old="02AB00000005",*next="02CD00000006";
    assert(device_prepare(&r,&a,&ticket,db,69,day,1,3,0,"",next)==DEVICE_LIMIT);
    assert(device_prepare(&r,&a,&ticket,db,69,day,1,3,5,old,old)==EXISTS);
    assert(device_prepare(&r,&a,&ticket,db,69,day,1,3,5,next,old)==STALE);
    assert(device_prepare(&r,&a,&ticket,db,69,day,1,3,5,old,"010000000000")==BAD_INPUT);
    assert(device_prepare(&r,&a,&ticket,db,69,day,1,3,5,old,"000000000000")==BAD_INPUT);
    assert(device_prepare(&r,&a,&bad,db,69,day,1,3,5,old,next)==FORBIDDEN);
    assert(!device_prepare(&r,&a,&ticket,db,69,day,1,3,5,old,next));
    assert(!sqlite3_exec(db,"CREATE TEMP TRIGGER fail BEFORE UPDATE ON device "
        "BEGIN SELECT RAISE(ABORT,'fault'); END",NULL,NULL,NULL));
    assert(customer_confirm(&r,&a,&ticket,db,70,day,1,r.token)==DB_ERROR);
    assert(!sqlite3_exec(db,"DROP TRIGGER fail",NULL,NULL,NULL));
    assert(!registry_next_device(db,1,0,&b) && b.id==5 && !strcmp(b.mac,old));
    assert(!device_prepare(&r,&a,&ticket,db,71,day,1,3,5,old,next));
    assert(!customer_confirm(&r,&a,&ticket,db,72,day,1,r.token));
    assert(customer_confirm(&r,&a,&ticket,db,72,day,1,r.token)==FORBIDDEN);
    assert(!registry_next_device(db,1,0,&b) && b.id==5 && !strcmp(b.mac,next));
    assert(!device_prepare(&r,&a,&ticket,db,73,day,1,4,5,next,""));
    assert(!customer_confirm(&r,&a,&ticket,db,74,day,1,r.token));
    assert(registry_next_device(db,1,0,&b)==MISSING);
    assert(!device_prepare(&r,&a,&ticket,db,75,day,1,5,0,"",next));
    assert(r.binding.id==6);
    assert(!customer_confirm(&r,&a,&ticket,db,76,day,1,r.token));
    assert(!sqlite3_close(db));
    assert(!store_open(argv[1],false,&db));
    assert(!registry_next_device(db,1,0,&b) && b.id==6 && !strcmp(b.mac,next));
    assert(!store_latest(db,1,&e) && !e.account.revision && e.account.plan.fee==500);
    assert(!store_apply(db,1,0,1,day,PAY,125,AUTO,&e));
    Plan plan=e.account.plan;
    assert(plan.credit==125 && !registry_profile(db,1,&found));
    assert(plan_prepare(&r,&a,&ticket,db,77,day,1,found.version,1,plan)==BAD_INPUT);
    plan.fee=750;
    plan.credit=0;
    plan.grace=7;
    plan.blocked=true;
    assert(plan_prepare(&r,&a,&bad,db,77,day,1,found.version,1,plan)==FORBIDDEN);
    assert(!plan_prepare(&r,&a,&ticket,db,77,day,1,found.version,1,plan));
    assert(!store_apply(db,1,1,2,day,PAY,50,AUTO,&e));
    assert(customer_confirm(&r,&a,&ticket,db,78,day,1,r.token)==STALE);
    assert(!plan_prepare(&r,&a,&ticket,db,79,day,1,found.version,2,plan));
    assert(!customer_confirm(&r,&a,&ticket,db,80,day,1,r.token));
    assert(customer_confirm(&r,&a,&ticket,db,80,day,1,r.token)==FORBIDDEN);
    assert(!store_latest(db,1,&e) && e.op==POLICY && e.account.revision==3);
    assert(e.account.plan.credit==175 && e.account.plan.fee==750 && e.account.plan.blocked);
    assert(!store_before(db,1,3,&e) && e.op==PAY && e.amount==50 && e.account.plan.fee==500);
    assert(store_apply(db,1,3,4,day,UNDO,0,AUTO,&e)==STALE);
    plan.fee=0;
    plan.blocked=false;
    assert(plan_prepare(&r,&a,&ticket,db,81,day,1,found.version,3,plan)==BAD_INPUT);
    plan.grace=5;
    assert(!plan_prepare(&r,&a,&ticket,db,82,day,1,found.version,3,plan));
    assert(!customer_confirm(&r,&a,&ticket,db,83,day,1,r.token));
    assert(!sqlite3_close(db));
    assert(!store_open(argv[1],false,&db));
    assert(!store_latest(db,1,&e) && billing_state(&e.account.plan,day)==FREE);
    assert(e.account.plan.credit==175 && e.account.plan.grace==5 && e.account.revision==4);
    assert(!rates_init(db));
    Rates rates;
    assert(!rates_latest(db,1,&rates) && !rates.revision && !rates.down && !rates.up);
    rates=(Rates){0,day,25,0,1};
    assert(rates_prepare(&r,&a,&bad,db,84,1,found.version,rates)==FORBIDDEN);
    assert(!rates_prepare(&r,&a,&ticket,db,84,1,found.version,rates));
    Rates other={0,day,10,33,2};
    assert(!rates_append(db,1,found.version,&other));
    assert(customer_confirm(&r,&a,&ticket,db,85,day,1,r.token)==STALE);
    rates.revision=1;
    assert(!rates_prepare(&r,&a,&ticket,db,86,1,found.version,rates));
    assert(!customer_confirm(&r,&a,&ticket,db,87,day,1,r.token));
    assert(!sqlite3_close(db));
    assert(!store_open(argv[1],false,&db) && !rates_init(db));
    assert(!rates_latest(db,1,&rates) && rates.revision==2 && rates.down==25 &&
           !rates.up && rates.priority==1);
    assert(!store_latest(db,1,&e) && e.account.revision==4 && e.account.plan.credit==175);
    rates.up=10000;
    assert(rates_append(db,1,found.version,&rates)==BAD_INPUT);
    later(db,&r,&a,&ticket,88);
    rates.up=9999;
    rates.priority=3;
    assert(rates_append(db,1,found.version,&rates)==BAD_INPUT);
    rates.priority=0;
    assert(rates_append(db,1,found.version-1,&rates)==STALE);
    assert(!sqlite3_exec(db,"CREATE TEMP TRIGGER deny BEFORE INSERT ON customer_rates "
        "BEGIN SELECT RAISE(ABORT,'fault'); END",NULL,NULL,NULL));
    assert(rates_append(db,1,found.version,&rates)==DB_ERROR);
    assert(!rates_latest(db,1,&rates) && rates.revision==2 && !rates.up);
    assert(!sqlite3_close(db));
    puts("PASS independent customer rates, conflict, rollback and restart");
    puts("PASS reviewed plan conflict, immutable receipts, credit, free and restart");
    puts("PASS reviewed device rollback, replace, detach, distinct reattach and restart");
    puts("PASS reviewed enrollment, Bengali name, cap, expiry, CSRF, conflict and unchanged plan");
}
