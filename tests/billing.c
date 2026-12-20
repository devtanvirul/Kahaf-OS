#include "../backend/billing.h"
#include <assert.h>
#include <stdio.h>
#include <inttypes.h>
#include <string.h>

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
    puts("C billing boundary and mutation checks passed");
    return 0;
}
