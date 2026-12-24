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
    return p->grace == -1 || ordinal(today)-ordinal(p->end) <= p->grace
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
    }
    *next = q;
    *months = n;
    return OK;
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
static enum Result post(Account *a, uint64_t req, int today, Plan base,
                        int64_t amount, enum Basis basis, Receipt *out)
{
    if (!out) return BAD_INPUT;
    Plan next;
    int months;
    enum Result rc = billing_quote(&base,today,amount,basis,&next,&months);
    if (rc != OK) return rc;
    if (!months && !amount) return BAD_INPUT;
    Account before = *a;
    before.plan = base;
    Account after = advance(*a,req,today,next);
    *out = (Receipt){before,after,amount,months};
    *a = after;
    return OK;
}

enum Result billing_pay(Account *a, uint64_t req, int today, int64_t amount,
                        enum Basis basis, Receipt *out)
{
    enum Result rc = guard(a,req,today);
    return rc == OK ? post(a,req,today,a->plan,amount,basis,out) : rc;
}

enum Result billing_undo(Account *a, uint64_t req, int today, const Receipt *old)
{
    enum Result rc = guard(a,req,today);
    if (rc != OK) return rc;
    if (!matches(a,old)) return STALE;
    *a = advance(*a,req,today,old->before.plan);
    return OK;
}

enum Result billing_correct(Account *a, uint64_t req, int today,
                            const Receipt *old, int64_t amount,
                            enum Basis basis, Receipt *out)
{
    enum Result rc = guard(a,req,today);
    if (rc != OK) return rc;
    if (!matches(a,old)) return STALE;
    return post(a,req,today,old->before.plan,amount,basis,out);
}

int billing_days(int from,int to) { return ordinal(to)-ordinal(from); }

int billing_grace_end(const Plan *p)
{
    if (!valid(p)) return -1;
    if (p->grace==-1) return 0;
    int target=ordinal(p->end);
    if (p->grace>ordinal(99991231)-target) return -1;
    target+=p->grace;
    int lo=p->end/10000,hi=9999;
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
