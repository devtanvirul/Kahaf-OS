#include "../backend/billing.h"
#include <assert.h>
#include <stdio.h>
#include <inttypes.h>
#include <string.h>

/* The bill of the grace period: a thirtieth of the fee for each day since the end. */
static void daily(void)
{
    Account a={.plan={20261031,31,66,500,0,false,false},.id=1},b;
    Receipt r,t;
    Plan q;
    int n;
    int64_t v;
    assert(!billing_overdue(&a,20261031) && billing_overdue(&a,20261101)==1);
    assert(billing_overdue(&a,20261227)==57);
    assert(!billing_charge(&a,20261227,&v) && v==950);
    assert(!billing_total(&a,20261227,1,&v) && v==1450);
    assert(!billing_total(&a,20261227,3,&v) && v==2450);
    /* What the customer page asks for buys one month from today and leaves nothing. */
    b=a;
    assert(!billing_pay(&b,1,20261227,1450,DAILY,&r) && r.months==1 && !b.plan.credit && b.plan.end==20270126);
    assert(!billing_undo(&b,2,20261227,&r) && b.plan.end==20261031 && !b.plan.credit);
    /* Without the days, as before 0.57.0, and from the old end. */
    assert(!billing_quote(&a.plan,20261227,1450,AUTO,&q,&n) && n==2 && q.credit==450);
    assert(!billing_quote(&a.plan,20261227,1450,PAID_END,&q,&n) && n==2 && q.end==20261231);
    assert(billing_quote(&a.plan,20261227,1450,DAILY,&q,&n)==BAD_INPUT);
    /* Too little: the money waits and is taken off the next bill. */
    b=a;
    assert(!billing_pay(&b,1,20261227,1449,DAILY,&r) && !r.months && b.plan.credit==1449 && b.plan.end==20261031);
    assert(!billing_total(&b,20261227,1,&v) && v==1);
    assert(!billing_total(&b,20261228,1,&v) && v==18);
    assert(!billing_pay(&b,2,20261228,18,DAILY,&r) && r.months==1 && !b.plan.credit && b.plan.end==20270127);
    /* A correction on a later day charges the days of the payment, not more. */
    b=a;
    assert(!billing_pay(&b,1,20261227,1540,DAILY,&r) && r.months==1 && b.plan.credit==90);
    assert(!billing_correct(&b,2,20261229,&r,1450,DAILY,&t) && t.months==1 && !b.plan.credit && b.plan.end==20270128);
    /* Without internet no day is added: after the grace period, or switched off by hand. */
    assert(billing_overdue(&a,20270105)==66 && billing_overdue(&a,20270401)==66);
    a.cut=20261110;
    assert(billing_overdue(&a,20261227)==10 && billing_overdue(&a,20261105)==5);
    a.cut=20261020;
    assert(!billing_overdue(&a,20261227));
    a.cut=0;
    a.plan.grace=-1;
    assert(billing_overdue(&a,20271031)==365);
    a.plan.grace=0;
    assert(!billing_overdue(&a,20261227) && !billing_total(&a,20261227,1,&v) && v==500);
    /* Whole taka, half and more upwards: 3.33, 6.67, 10 and 0.5. */
    a.plan.grace=5;
    a.plan.fee=100;
    const int64_t taka[]={0,3,7,10,13,17};
    for (int i=1;i<6;i++) assert(!billing_charge(&a,20261100+i,&v) && v==taka[i]);
    a.plan.fee=15;
    assert(!billing_charge(&a,20261101,&v) && v==1);
    /* Within the paid time nothing differs from AUTO. */
    a.plan.fee=500;
    assert(!billing_daily(&a,20261020,500,&q,&n) && n==1 && q.end==20261130);
    a.plan.fee=0;
    assert(!billing_overdue(&a,20261105) && billing_total(&a,20261105,1,&v)==BAD_INPUT);
    a.plan.fee=INT64_MAX;
    assert(billing_charge(&a,20261105,&v)==RANGE_ERROR && billing_daily(&a,20261105,1,&q,&n)==RANGE_ERROR);
    a.plan.fee=1;
    assert(billing_daily(&a,20261101,121,&q,&n)==RANGE_ERROR && billing_daily(&a,20261101,120,&q,&n)==OK && n==120);
    a.plan.fee=500;
    /* Each day costs as much or more than the day before, and paying it is always exactly enough. */
    for (int64_t fee=1;fee<2000;fee+=37) for (int day=20261101;day<=20261130;day++) {
        a=(Account){.plan={20261031,31,20,fee,0,false,false},.id=1};
        assert(!billing_total(&a,day,2,&v) && !billing_daily(&a,day,v,&q,&n) && n==2 && !q.credit);
        assert(!billing_daily(&a,day,v-1,&q,&n) && n==(v-1-(v-2*fee)>=fee));
    }
}

int main(int argc, char **argv)
{
    Plan p = {20261218,18,5,700,0,false,false}, q;
    int n, today=20261220;
    if (argc==2 && !strcmp(argv[1],"oracle")) {
        int basis;
        int64_t amount;
        while (scanf("%d%d%d%" SCNd64 "%" SCNd64 "%d%d%" SCNd64,
                     &p.end,&p.anchor,&p.grace,&p.fee,&p.credit,&today,&basis,&amount)==8) {
            assert(billing_quote(&p,today,amount,basis,&q,&n)==OK);
            printf("%d %d %d %d %" PRId64 "\n", billing_state(&p,today),q.end,q.anchor,n,q.credit);
        }
        return 0;
    }
    assert(billing_state(&p,20261218)==ACTIVE);
    assert(billing_state(&p,20261219)==GRACE);
    assert(billing_state(&p,20261223)==GRACE);
    assert(billing_state(&p,20261224)==EXPIRED);
    p.grace=0;
    assert(billing_state(&p,20261219)==EXPIRED);
    p.grace=-1;
    assert(billing_state(&p,20991231)==GRACE);
    assert(billing_state(&p,21000229)==INVALID);
    assert(billing_state(&p,20000229)==ACTIVE);
    p.fee=0;
    assert(billing_state(&p,today)==FREE);
    assert(billing_quote(&p,today,1,AUTO,&q,&n)==BAD_INPUT);
    p.forced=true;
    assert(billing_state(&p,today)==EXPIRED);
    p.blocked=true;
    assert(billing_state(&p,today)==BLOCKED);
    p.fee=700;
    Account a={.plan=p,.id=1};
    Receipt r,t;
    assert(billing_pay(&a,1,today,2150,AUTO,&r)==OK);
    assert(r.months==3 && a.plan.credit==50 && a.plan.end==20270319);
    assert(!a.plan.forced && billing_state(&a.plan,today)==BLOCKED);
    assert(billing_pay(&a,1,today,2150,AUTO,&t)==REPLAY);
    assert(billing_undo(&a,2,today-1,&r)==CLOCK_BACK);
    assert(billing_correct(&a,2,today,&r,-1,AUTO,&t)==BAD_INPUT);
    assert(a.revision==1 && a.plan.credit==50);
    assert(billing_correct(&a,2,today,&r,500,AUTO,&t)==OK);
    assert(a.plan.credit==500 && a.plan.forced && a.plan.end==p.end);
    int64_t cost;
    assert(billing_amount(&a.plan,2,&cost)==OK && cost==900);
    assert(billing_undo(&a,3,today,&r)==STALE);
    a.id=2;
    assert(billing_undo(&a,3,today,&t)==STALE);
    a.id=1;
    a.plan.blocked=false;
    assert(billing_undo(&a,3,today,&t)==STALE);
    a.plan.blocked=true;
    assert(billing_undo(&a,3,today,&t)==OK && a.plan.credit==0);
    assert(billing_undo(&a,4,today,&t)==STALE);
    assert(billing_pay(&a,4,today,0,AUTO,&r)==BAD_INPUT);
    assert(billing_pay(&a,4,today,350,AUTO,&r)==OK);
    assert(billing_pay(&a,5,today,350,PAID_END,&t)==OK);
    assert(a.plan.end==20270118 && a.plan.credit==0 && a.plan.blocked);
    assert(billing_undo(&a,6,today,&t)==OK && a.plan.credit==350);
    assert(billing_pay(&a,7,today,INT64_MAX,AUTO,&r)==RANGE_ERROR);
    p=(Plan){20240131,31,5,1,0,false,false};
    assert(billing_quote(&p,20240131,1,AUTO,&q,&n)==OK && q.end==20240229);
    assert(billing_quote(&q,20240229,1,AUTO,&p,&n)==OK && p.end==20240331);
    assert(billing_quote(&p,today,120,AUTO,&q,&n)==OK);
    assert(billing_quote(&p,today,121,AUTO,&q,&n)==RANGE_ERROR);
    p.end=99991231;
    assert(billing_quote(&p,today,1,PAID_END,&q,&n)==RANGE_ERROR);
    p.fee=INT64_MAX;
    assert(billing_amount(&p,2,&cost)==RANGE_ERROR);
    a.revision=UINT64_MAX;
    assert(billing_pay(&a,9,today,100,AUTO,&r)==RANGE_ERROR);
    daily();
    puts("C billing boundary and mutation checks passed");
    return 0;
}
