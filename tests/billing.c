#include "../backend/billing.h"
#include <assert.h>
#include <stdio.h>
#include <inttypes.h>
#include <string.h>

/* The bill of the grace period: a thirtieth of the fee for each day since the end. */
static void monthly_policy(void)
{
    Account a={.id=1,.plan={20261230,30,6,250,0,false,false},.monthly_only=true};
    Receipt r;
    int64_t due;
    assert(!billing_total(&a,20261231,1,&due) && due==250);
    assert(billing_state(&a.plan,20270105)==GRACE && billing_state(&a.plan,20270106)==EXPIRED);
    assert(!billing_pay(&a,1,20261231,250,DAILY,&r) && a.plan.end==20270130);
    assert(!billing_pay(&a,2,20270131,250,AUTO,&r) && a.plan.end==20270228);
    assert(!billing_pay(&a,3,20270301,250,DAILY,&r) && a.plan.end==20270330);
    Account fixed={.id=2,.plan=a.plan,.monthly_only=true};
    fixed.plan.end=20270131;
    fixed.plan.anchor=31;
    fixed.bill_day=30;
    fixed.grace_day=5;
    assert(!billing_pay(&fixed,4,20270201,250,PAID_END,&r));
    assert(fixed.plan.end==20270228 && billing_grace_end(&fixed.plan)==20270305);
    assert(!billing_pay(&fixed,5,20270301,250,DAILY,&r));
    assert(fixed.plan.end==20270330 && billing_grace_end(&fixed.plan)==20270405);
    a.plan.fee=150;
    assert(!billing_total(&a,20270331,1,&due) && due==150);
    assert(!billing_total(&a,20270430,1,&due) && due==150);
    assert(!billing_total(&a,20270501,1,&due) && due==300);
    assert(!billing_pay(&a,4,20270501,100,DAILY,&r) && a.plan.credit==100);
    assert(!billing_total(&a,20270501,1,&due) && due==200);
    assert(!billing_undo(&a,5,20270501,&r) && !a.plan.credit);
}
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

/* "Pay next month": whole months, and the day the owner chose. */
static void later(void)
{
    Account a={.plan={20261225,25,5,500,0,false,false},.id=1},b,c;
    Receipt r,t;
    Plan q;
    int from,to;
    int64_t v;
    assert(billing_postpone(&a,20261225,20270205,false,&q)==BAD_INPUT);
    assert(billing_postpone(&a,20261228,0,false,&q)==BAD_INPUT);
    assert(billing_postpone(&a,20261228,20261224,false,&q)==BAD_INPUT);
    assert(billing_postpone(&a,20261228,20270231,false,&q)==BAD_INPUT);
    assert(!billing_months(&a,20261228) && !billing_promised(&a.plan) && billing_usual(&a.plan)==5);
    b=a;
    b.plan.blocked=true;
    assert(billing_postpone(&b,20261228,20270205,false,&q)==BAD_INPUT);
    b=a;
    b.plan.fee=0;
    assert(billing_postpone(&b,20261228,20270205,false,&q)==BAD_INPUT);
    assert(!billing_postpone(&a,20261228,20270205,false,&q));
    assert(billing_promised(&q) && billing_usual(&q)==5 && q.end==20261225 && billing_grace_end(&q)==20270205);
    a.plan=q;
    /* Each month begun is due as a whole. No day is charged. */
    assert(billing_state(&a.plan,20270205)==GRACE && billing_state(&a.plan,20270206)==EXPIRED);
    assert(billing_months(&a,20270125)==1 && billing_months(&a,20270126)==2 && billing_months(&a,20270401)==2);
    assert(!billing_overdue(&a,20270201) && !billing_charge(&a,20270201,&v) && !v);
    assert(!billing_total(&a,20270125,1,&v) && v==500 && !billing_total(&a,20270126,1,&v) && v==1000);
    assert(!billing_total(&a,20270126,3,&v) && v==2000);
    billing_month(&a.plan,1,&from,&to);
    assert(from==20261226 && to==20270125);
    billing_month(&a.plan,2,&from,&to);
    assert(from==20270126 && to==20270225);
    /* Both months together: from the old end, and the usual grace days again. */
    b=a;
    assert(!billing_pay(&b,1,20270201,1000,DAILY,&r) && r.months==2 && b.plan.end==20270225 && b.plan.grace==5 && !b.plan.credit);
    /* One month: the oldest. The chosen day stays. */
    b=a;
    assert(!billing_pay(&b,1,20270201,700,DAILY,&r) && r.months==1 && b.plan.end==20270125 && b.plan.credit==200);
    assert(billing_promised(&b.plan) && billing_grace_end(&b.plan)==20270205 && billing_months(&b,20270201)==1);
    assert(!billing_total(&b,20270201,1,&v) && v==300);
    /* Undone, and corrected on a later day, nothing of it is lost. */
    c=b;
    assert(!billing_undo(&c,2,20270202,&r) && c.plan.grace==a.plan.grace && c.plan.end==20261225 && !c.plan.credit);
    c=b;
    assert(!billing_correct(&c,2,20270202,&r,1000,DAILY,&t) && t.months==2 && c.plan.end==20270225 && c.plan.grace==5);
    /* Less than a month waits. */
    b=a;
    assert(!billing_pay(&b,1,20270101,499,DAILY,&r) && !r.months && b.plan.credit==499 && b.plan.grace==a.plan.grace);
    /* Ten days without internet come on top when all is paid, and are nobody's debt. */
    b=a;
    assert(!billing_pay(&b,1,20270216,1000,DAILY,&r) && r.months==2 && b.plan.end==20270307 && b.plan.anchor==7 && b.plan.grace==5);
    b=a;
    assert(!billing_pay(&b,1,20270216,500,DAILY,&r) && r.months==1 && b.plan.end==20270125);
    assert(billing_state(&b.plan,20270216)==EXPIRED && billing_months(&b,20270216)==1);
    /* On again after that: the days off stay due, or move the end if the owner says so. */
    assert(!billing_postpone(&a,20270216,20270228,false,&q) && q.end==20261225 && billing_grace_end(&q)==20270228);
    assert(!billing_postpone(&a,20270216,20270228,true,&q) && q.end==20270104 && q.anchor==4 && billing_grace_end(&q)==20270228);
    b=a;
    b.plan=q;
    assert(billing_months(&b,20270216)==2);
    /* Off now, another day, and back to the usual days. */
    assert(!billing_postpone(&a,20270115,20270114,false,&q) && billing_state(&q,20270115)==EXPIRED && q.end==a.plan.end);
    assert(!billing_postpone(&a,20270115,20270301,false,&q) && billing_grace_end(&q)==20270301 && q.end==a.plan.end);
    assert(!billing_postpone(&a,20270115,0,false,&q) && q.grace==5);
    /* An unlimited grace period comes back as such. */
    a.plan.grace=-1;
    assert(!billing_postpone(&a,20270115,20270201,false,&q) && billing_promised(&q) && billing_usual(&q)==-1);
    a.plan=q;
    assert(billing_state(&a.plan,20270202)==EXPIRED);
    assert(!billing_pay(&a,1,20270120,500,DAILY,&r) && a.plan.grace==-1);
    /* The last day of each month stays the last. */
    a=(Account){.plan={20270131,31,3,300,0,false,false},.id=1};
    assert(!billing_postpone(&a,20270201,20270410,false,&q));
    a.plan=q;
    billing_month(&a.plan,2,&from,&to);
    assert(from==20270301 && to==20270331);
    assert(billing_months(&a,20270401)==3 && !billing_pay(&a,1,20270401,900,DAILY,&r) && a.plan.end==20270430);
    /* From every day, what is asked for is exactly enough, and one taka less is not. */
    for (int day=1;day<=58;day++) {
        a=(Account){.plan={20270131,31,3,300,0,false,false},.id=1};
        int today=day<=28 ? 20270200+day : 20270300+day-28;
        assert(!billing_postpone(&a,20270201,20270320,false,&a.plan));
        assert(!billing_total(&a,today,1,&v) && !billing_daily(&a,today,v,&q,&to));
        assert(billing_state(&q,today)==ACTIVE && !q.credit && !billing_promised(&q));
        assert(!billing_daily(&a,today,v-1,&q,&to) && billing_state(&q,today)!=ACTIVE);
    }
}

/* What the owner asked for: months pile up, any amount clears the oldest ones. */
static void arrears(void)
{
    Account a={.plan={20261130,30,5,200,0,false,false},.id=1},b;
    Receipt r;
    Plan q;
    int64_t v;
    /* Off since 6 December. Two months are due, and 200 leaves one. */
    assert(!billing_postpone(&a,20270101,20270107,false,&a.plan));
    assert(a.plan.end==20261130 && billing_state(&a.plan,20270107)==GRACE && billing_state(&a.plan,20270108)==EXPIRED);
    assert(billing_months(&a,20270101)==2 && !billing_total(&a,20270101,1,&v) && v==400);
    assert(!billing_pay(&a,1,20270101,200,DAILY,&r) && r.months==1 && a.plan.end==20261230 && !a.plan.credit);
    assert(billing_months(&a,20270101)==1 && !billing_total(&a,20270101,1,&v) && v==200 && billing_grace_end(&a.plan)==20270107);
    /* The same money waited as credit before the day was set. */
    a=(Account){.plan={20261130,30,5,200,200,false,false},.id=1};
    assert(!billing_postpone(&a,20270101,20270107,false,&q) && q.end==20261230 && !q.credit && billing_grace_end(&q)==20270107);
    b=a;
    b.plan=q;
    assert(billing_months(&b,20270101)==1);
    /* A promise of 0.69 still holds such credit. Shown as paid, stored as it was. */
    a.plan.grace=PROMISE*7+38;
    b=a;
    assert(billing_months(&b,20270101)==2);
    billing_settled(&b,20270101);
    assert(billing_months(&b,20270101)==1 && !b.plan.credit && billing_grace_end(&b.plan)==20270107 && b.revision==a.revision);
    assert(!billing_total(&b,20270101,1,&v) && v==200 && !billing_total(&a,20270101,1,&v) && v==200);
    /* Credit for everything ends the agreement, and is never only shown. */
    a.plan.credit=450;
    b=a;
    billing_settled(&b,20270101);
    assert(b.plan.credit==450 && b.plan.end==20261130);
    assert(!billing_postpone(&a,20270101,20270107,false,&q) && q.end==20270130 && q.credit==50 && !billing_promised(&q));
    /* 350 of 600, and any other amount, for up to 24 unpaid months. */
    a=(Account){.plan={20260831,31,5,150,0,false,false},.id=1};
    assert(!billing_postpone(&a,20261215,20261231,false,&a.plan) && billing_months(&a,20261215)==4);
    assert(!billing_pay(&a,1,20261215,350,DAILY,&r) && r.months==2 && a.plan.end==20261031 && a.plan.credit==50);
    assert(billing_months(&a,20261215)==2 && !billing_total(&a,20261215,1,&v) && v==250 && billing_grace_end(&a.plan)==20261231);
    for (int n=1;n<=24;n++) for (int pay=1;pay<=150*n;pay+=7) {
        int today=20261115,end=billing_shift(today,-30*n);
        a=(Account){.plan={end,end%100,5,150,0,false,false},.id=1};
        assert(!billing_postpone(&a,today,20261130,false,&a.plan));
        int due=billing_months(&a,today);
        int64_t before,after;
        assert(due>=n-1 && !billing_total(&a,today,1,&before) && before==150*due);
        assert(!billing_pay(&a,1,today,pay,DAILY,&r) && r.months==pay/150 && a.plan.credit==pay%150);
        if (pay>=before) { assert(a.plan.end>=today); continue; }
        assert(billing_months(&a,today)==due-pay/150 && !billing_total(&a,today,1,&after) && after==before-pay);
        assert(billing_grace_end(&a.plan)==20261130);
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
    monthly_policy();
    daily();
    later();
    arrears();
    puts("C billing boundary and mutation checks passed");
    return 0;
}
