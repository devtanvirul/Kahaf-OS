#include "billing.h"

static int days(int year, int month)
{
    static const int lengths[] = {0,31,28,31,30,31,30,31,31,30,31,30,31};
    return lengths[month] + (month == 2 && year%4 == 0 &&
                             (year%100 != 0 || year%400 == 0));
}

static bool date_ok(int date)
{
    int m = date/100%100, d = date%100;
    return date >= 10000101 && date <= 99991231 && m >= 1 && m <= 12 &&
           d >= 1 && d <= days(date/10000,m);
}

static int ordinal(int date)
{
    int y = date/10000 - 1;
    int n = 365*y + y/4 - y/100 + y/400 + date%100;
    for (int m=1; m<date/100%100; ++m) n += days(y+1,m);
    return n;
}

static int extend(int date, int months, int anchor)
{
    int m = date/100%100 - 1 + months;
    int y = date/10000 + m/12;
    m = m%12 + 1;
    int last = days(y,m);
    return y*10000 + m*100 + (anchor < last ? anchor : last);
}

static int yesterday(int date)
{
    if (date%100 > 1) return date-1;
    int m = date/100%100 - 1, y = date/10000;
    if (!m) { m=12; --y; }
    return y*10000 + m*100 + days(y,m);
}

/* 0 beyond year 9999. */
static int calendar(int target)
{
    int lo=1000,hi=9999;
    if (target>ordinal(99991231)) return 0;
    while (lo<hi) {
        int mid=lo+(hi-lo+1)/2;
        if (ordinal(mid*10000+101)<=target) lo=mid;
        else hi=mid-1;
    }
    int day=target-ordinal(lo*10000+101)+1,m=1;
    while (day>days(lo,m)) {
        day-=days(lo,m);
        m++;
    }
    return lo*10000+m*100+day;
}

static int shift(int date,int by) { return calendar(ordinal(date)+by); }
int billing_shift(int date,int days) { return shift(date,days); }

bool billing_promised(const Plan *p) { return p->grace>=PROMISE && p->grace<PROMISE*10002; }

int billing_usual(const Plan *p) { return billing_promised(p) ? p->grace/PROMISE-2 : p->grace; }

/* Days with internet after the end. */
static int spare(const Plan *p) { return billing_promised(p) ? p->grace%PROMISE : p->grace; }

static bool valid(const Plan *p)
{
    return p && date_ok(p->end) && p->anchor >= 1 && p->anchor <= 31 &&
           p->fee >= 0 && p->credit >= 0 && p->grace >= -1;
}

enum State billing_state(const Plan *p, int today)
{
    if (!valid(p) || !date_ok(today)) return INVALID;
    if (p->blocked) return BLOCKED;
    if (p->forced) return EXPIRED;
    if (!p->fee) return FREE;
    if (today <= p->end) return ACTIVE;
    return p->grace == -1 || ordinal(today)-ordinal(p->end) <= spare(p)
           ? GRACE : EXPIRED;
}

enum Result billing_amount(const Plan *p, int months, int64_t *amount)
{
    if (!valid(p) || !p->fee || !amount || months<1 || months>120) return BAD_INPUT;
    if (p->fee > INT64_MAX/months) return RANGE_ERROR;
    int64_t total = months*p->fee;
    *amount = total > p->credit ? total-p->credit : 0;
    return OK;
}

/* The end has moved. A promise that is kept ends, otherwise its day stays. */
static void settle(const Plan *p, Plan *q, int today)
{
    if (!billing_promised(p)) return;
    int left=ordinal(p->end)+spare(p)-ordinal(q->end);
    q->grace=q->end>=today || left<=0 ? billing_usual(p) : p->grace/PROMISE*PROMISE+left;
}

enum Result billing_quote(const Plan *p, int today, int64_t amount,
                          enum Basis basis, Plan *next, int *months)
{
    if (!valid(p) || !date_ok(today) || !p->fee || amount < 0 || !next ||
        !months || (basis != AUTO && basis != PAID_END)) return BAD_INPUT;
    if (amount > INT64_MAX-p->credit) return RANGE_ERROR;
    int64_t total = p->credit + amount;
    if (total/p->fee > 120) return RANGE_ERROR;
    int n = (int)(total/p->fee);
    Plan q = *p;
    q.credit = total%p->fee;
    if (n) {
        if (basis == AUTO && today > p->end) {
            q.end = yesterday(extend(today,n,today%100));
            q.anchor = q.end%100;
        } else q.end = extend(p->end,n,p->anchor);
        if (!date_ok(q.end)) return RANGE_ERROR;
        q.forced = false;
        settle(p,&q,today);
    }
    *next = q;
    *months = n;
    return OK;
}

int billing_overdue(const Account *a, int today)
{
    if (!a || !valid(&a->plan) || !date_ok(today) || !a->plan.fee || billing_promised(&a->plan)) return 0;
    if (a->monthly_only) return 0;
    if (a->cut && a->cut < today) today = a->cut;
    int n = billing_days(a->plan.end,today);
    if (a->plan.grace >= 0 && n > a->plan.grace) n = a->plan.grace;
    return n > 0 ? n : 0;
}

/* The last day with internet, or 0 without an end. */
static int last_day(const Account *a)
{
    const Plan *p=&a->plan;
    int last=p->grace==-1 ? 0 : shift(p->end,spare(p));
    if ((p->blocked || p->forced) && a->cut && (!last || a->cut<last)) last=a->cut>p->end ? a->cut : p->end;
    return last;
}

/* The day that has to be paid for: today, or the one after the last with internet. */
static int wanted(const Account *a, int today)
{
    int last=last_day(a);
    return last && today>last ? shift(last,1) : today;
}

int billing_months(const Account *a, int today)
{
    if (!a || !valid(&a->plan) || !date_ok(today) || !a->plan.fee || !billing_promised(&a->plan)) return 0;
    int day=wanted(a,today),n=1;
    while (n<PROMISE && extend(a->plan.end,n,a->plan.anchor)<day) n++;
    return n;
}

void billing_month(const Plan *p, int n, int *from, int *to)
{
    *from=shift(n>1 ? extend(p->end,n-1,p->anchor) : p->end,1);
    *to=extend(p->end,n,p->anchor);
}

enum Result billing_postpone(const Account *a, int today, int until, bool skip, Plan *next)
{
    if (!a || !valid(&a->plan) || !date_ok(today) || !next) return BAD_INPUT;
    Plan q=a->plan;
    if (!q.fee || q.blocked || today<=q.end) return BAD_INPUT;
    if (!until) {
        if (!billing_promised(&q)) return BAD_INPUT;
        q.grace=billing_usual(&q);
        *next=q;
        return OK;
    }
    if (!date_ok(until) || until<q.end) return BAD_INPUT;
    int last=last_day(a);
    if (until>=today) {
        if (skip && last && today>last) {
            int gone=billing_days(last,today)-1;
            if (gone) {
                q.end=shift(q.end,gone);
                q.anchor=q.end%100;
            }
        }
        q.forced=false;
        if (q.credit>=q.fee) {
            if (q.credit/q.fee>120) return RANGE_ERROR;
            q.end=extend(q.end,(int)(q.credit/q.fee),q.anchor);
            if (!date_ok(q.end)) return RANGE_ERROR;
            q.credit%=q.fee;
            if (q.end>=today) {
                /* The credit pays everything, so there is nothing to agree on. */
                q.grace=billing_usual(&q);
                *next=q;
                return OK;
            }
        }
    }
    int left=billing_days(q.end,until);
    if (left>=PROMISE || billing_usual(&q)>=PROMISE) return RANGE_ERROR;
    q.grace=PROMISE*(billing_usual(&q)+2)+left;
    *next=q;
    return OK;
}

enum Result billing_charge(const Account *a, int today, int64_t *charge)
{
    if (!a || !valid(&a->plan) || !date_ok(today) || !charge) return BAD_INPUT;
    int n = billing_overdue(a,today);
    if (n && a->plan.fee > (INT64_MAX-15)/n) return RANGE_ERROR;
    *charge = (n*a->plan.fee+15)/30;
    return OK;
}

int billing_periods(const Account *a,int today)
{
    if (!a || !valid(&a->plan) || !date_ok(today) || !a->plan.fee) return 0;
    if (billing_promised(&a->plan)) return billing_months(a,today);
    int periods=1;
    if (a->monthly_only) {
        const int day=a->bill_day ? a->bill_day : a->plan.anchor;
        while (periods<=120 && extend(a->plan.end,periods,day)<today) periods++;
    }
    return periods;
}

enum Result billing_total(const Account *a, int today, int months, int64_t *amount)
{
    int64_t charge;
    enum Result rc = billing_charge(a,today,&charge);
    if (rc != OK) return rc;
    if (!a->plan.fee || !amount || months<1 || months>120) return BAD_INPUT;
    months+=billing_periods(a,today)-1;
    if (months>120 || a->plan.fee > (INT64_MAX-charge)/months) return RANGE_ERROR;
    int64_t total = months*a->plan.fee + charge;
    *amount = total > a->plan.credit ? total-a->plan.credit : 0;
    return OK;
}

/* Whole months, the oldest first. The days without internet after the promised
 * day are added once everything is paid. */
static enum Result billing_kept(const Account *a, int today, int64_t amount, Plan *next, int *months)
{
    const Plan *p=&a->plan;
    int64_t total=p->credit+amount;
    if (total/p->fee>120) return RANGE_ERROR;
    int n=(int)(total/p->fee);
    Plan q=*p;
    q.credit=total%p->fee;
    if (n) {
        int day=wanted(a,today);
        q.end=extend(p->end,n,p->anchor);
        if (date_ok(q.end) && q.end>=day) {
            if (day<today) {
                q.end=shift(q.end,billing_days(day,today));
                q.anchor=q.end%100;
            }
            q.forced=false;
        }
        if (!date_ok(q.end)) return RANGE_ERROR;
        settle(p,&q,today);
    }
    *next=q;
    *months=n;
    return OK;
}

void billing_settled(Account *a,int today)
{
    Plan q;
    int n;
    if (!a || !billing_promised(&a->plan) || !a->plan.fee || a->plan.credit<a->plan.fee ||
        billing_kept(a,today,0,&q,&n) || !n || q.end>=today || !billing_promised(&q)) return;
    a->plan=q;
}

enum Result billing_daily(const Account *a, int today, int64_t amount, Plan *next, int *months)
{
    int64_t charge;
    enum Result rc = billing_charge(a,today,&charge);
    if (rc != OK) return rc;
    if (!a->plan.fee || amount < 0 || !next || !months) return BAD_INPUT;
    if (amount > INT64_MAX-a->plan.credit) return RANGE_ERROR;
    if (billing_promised(&a->plan)) return billing_kept(a,today,amount,next,months);
    if (a->monthly_only) {
        if (a->bill_day<0 || a->bill_day>31 || a->grace_day<0 || a->grace_day>31) return BAD_INPUT;
        enum Result result=billing_quote(&a->plan,today,amount,PAID_END,next,months);
        if (result || !*months) return result;
        if (a->bill_day) {
            next->anchor=a->bill_day;
            next->end=extend(a->plan.end,*months,a->bill_day);
        }
        if (a->grace_day) {
            int until=extend(next->end,1,a->grace_day);
            if (!date_ok(until)) return RANGE_ERROR;
            next->grace=billing_days(next->end,until);
        }
        return OK;
    }
    int64_t total = a->plan.credit + amount;
    if (total < charge || total-charge < a->plan.fee) {
        /* Too little for a month. All of it waits as credit, and the days stay due. */
        *next = a->plan;
        next->credit = total;
        *months = 0;
        return OK;
    }
    Plan p = a->plan;
    p.credit = total-charge;
    return billing_quote(&p,today,0,AUTO,next,months);
}

static enum Result guard(const Account *a, uint64_t req, int today)
{
    if (!a || !a->id || !valid(&a->plan) || !req || !date_ok(today) ||
        (a->last_day && !date_ok(a->last_day))) return BAD_INPUT;
    if (req <= a->last_request) return REPLAY;
    if (a->revision == UINT64_MAX) return RANGE_ERROR;
    return today < a->last_day ? CLOCK_BACK : OK;
}

static Account advance(Account a, uint64_t req, int today, Plan p)
{
    a.plan = p;
    a.last_request = req;
    a.last_day = today;
    ++a.revision;
    if (!p.blocked && !p.forced) a.cut = 0;
    return a;
}

static bool matches(const Account *a, const Receipt *r)
{
    if (!r || r->before.id != a->id || !valid(&r->before.plan)) return false;
    const Account *b = &r->after;
    const Plan *p = &a->plan, *q = &b->plan;
    return a->id == b->id && a->revision == b->revision &&
           a->last_request == b->last_request && a->last_day == b->last_day &&
           p->end == q->end && p->anchor == q->anchor && p->grace == q->grace &&
           p->fee == q->fee && p->credit == q->credit &&
           p->blocked == q->blocked && p->forced == q->forced;
}

/* Stage the replacement before writing anything. Only trusted ledger
   snapshots may be used as the source for undo or correction. */
static enum Result post(Account *a, uint64_t req, int today, Account base,
                        int used_until, int64_t amount, enum Basis basis, Receipt *out)
{
    if (!out) return BAD_INPUT;
    Plan next;
    int months;
    enum Result rc;
    base.monthly_only=a->monthly_only;
    base.bill_day=a->bill_day;
    base.grace_day=a->grace_day;
    if (base.monthly_only && (basis==AUTO || basis==PAID_END)) basis=DAILY;
    if (basis == DAILY && billing_promised(&base.plan)) {
        /* As it was on the day of the payment, also when that is corrected later. */
        rc = billing_daily(&base,used_until,amount,&next,&months);
    } else if (basis == DAILY) {
        /* The new month starts today, also when a payment is corrected later.
           The days are charged as of the payment that is replaced. */
        if (!base.cut || base.cut > used_until) base.cut = used_until;
        rc = billing_daily(&base,today,amount,&next,&months);
    } else rc = billing_quote(&base.plan,today,amount,basis,&next,&months);
    if (rc != OK) return rc;
    if (!months && !amount) return BAD_INPUT;
    Account before = *a;
    before.plan = base.plan;
    Account after = advance(*a,req,today,next);
    *out = (Receipt){before,after,amount,months};
    *a = after;
    return OK;
}

enum Result billing_pay(Account *a, uint64_t req, int today, int64_t amount,
                        enum Basis basis, Receipt *out)
{
    enum Result rc = guard(a,req,today);
    return rc == OK ? post(a,req,today,*a,today,amount,basis,out) : rc;
}

enum Result billing_undo(Account *a, uint64_t req, int today, const Receipt *old)
{
    enum Result rc = guard(a,req,today);
    if (rc != OK) return rc;
    if (!matches(a,old)) return STALE;
    *a = advance(*a,req,today,old->before.plan);
    a->cut = old->before.cut;
    return OK;
}

enum Result billing_correct(Account *a, uint64_t req, int today,
                            const Receipt *old, int64_t amount,
                            enum Basis basis, Receipt *out)
{
    enum Result rc = guard(a,req,today);
    if (rc != OK) return rc;
    if (!matches(a,old)) return STALE;
    return post(a,req,today,old->before,old->after.last_day,amount,basis,out);
}

int billing_days(int from,int to) { return ordinal(to)-ordinal(from); }

int billing_grace_end(const Plan *p)
{
    if (!valid(p)) return -1;
    if (p->grace==-1) return 0;
    if (spare(p)>ordinal(99991231)-ordinal(p->end)) return -1;
    return shift(p->end,spare(p));
}
