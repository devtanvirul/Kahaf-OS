#define _GNU_SOURCE
#include "shaping.h"
#include <errno.h>
#include <sys/timerfd.h>
#include <unistd.h>

/* Linux lab only. DHCP and IPv6 records use absolute Unix seconds.
 * A new complete snapshot replaces the previous deadline on the same fd. */
int shaping_timer_arm(int fd,const ShapingEvidence *e)
{
    if (!e || !e->v4 || !e->now || e->now<e->v4->clock ||
        e->v4->count>LEASE_LIMIT || e->count>256 || (e->count && !e->v6))
        return BAD_INPUT;
    uint64_t next=0;
    for (size_t i=0;i<e->v4->count+e->count;i++) {
        uint64_t end=i<e->v4->count ? e->v4->items[i].expires :
            e->v6[i-e->v4->count].expires;
        if (end>e->now && (!next || end<next)) next=end;
    }
    struct itimerspec spec={0};
    spec.it_value.tv_sec=(time_t)next;
    if (spec.it_value.tv_sec<0 || (uint64_t)spec.it_value.tv_sec!=next) return BAD_INPUT;
    return timerfd_settime(fd,TFD_TIMER_ABSTIME|TFD_TIMER_CANCEL_ON_SET,&spec,NULL) ? DB_ERROR : OK;
}

static int fired_at(int fd,ShapingEvidence *e)
{
    uint64_t fired;
    ssize_t n;
    do n=read(fd,&fired,sizeof fired); while (n<0 && errno==EINTR);
    struct timespec now;
    if (n!=(ssize_t)sizeof fired || !fired || !e ||
        clock_gettime(CLOCK_REALTIME,&now) || now.tv_sec<=0 ||
        (uint64_t)now.tv_sec<e->now) return STALE;
    e->now=(uint64_t)now.tv_sec;
    return OK;
}

int shaping_deadline6(int fd,sqlite3 *db,const ShapingLease *leases,size_t count,
                      ShapingEvidence *e,FILE *queues,FILE *rules)
{
    int rc=fired_at(fd,e);
    if (!rc) rc=shaping_refresh6(db,leases,count,e,queues,rules);
    return rc ? rc : shaping_timer_arm(fd,e);
}

int shaping_timer_refresh(int fd,sqlite3 *db,const ShapingLease *candidates,size_t count,
                          ShapingEvidence *e,FILE *queues,FILE *rules)
{
    int rc=fired_at(fd,e);
    if (!rc) rc=shaping_refresh(db,candidates,count,e,queues,rules);
    return rc ? rc : shaping_timer_arm(fd,e);
}

#include "source.h"
#include <poll.h>
#include <string.h>

/* Run in the private lab producer directory. Always rescan on startup,
 * at a deadline and every 200 ms, even without filesystem notifications.
 * Return one complete generation per change, including empty withdrawals. */
int shaping_watch_next(int fd,uint64_t generation,sqlite3 *db,const ShapingLease *candidates,
                       size_t count,ShapingEvidence *e,FILE *queues,FILE *rules)
{
    if (fd<0 || !generation || !e || !e->v4 || e->v4->count>LEASE_LIMIT) return BAD_INPUT;
    LeaseTable *table=e->v4;
    for (;;) {
        bool initial=!table->revision;
        struct pollfd p={.fd=fd,.events=POLLIN};
        int rc=poll(&p,1,initial ? 0 : 200);
        if (rc<0 && errno==EINTR) continue;
        if (rc<0 || (p.revents & ~POLLIN)) return DB_ERROR;
        if (rc) {
            uint64_t ticks;
            if (read(fd,&ticks,sizeof ticks)!=(ssize_t)sizeof ticks) return STALE;
        }
        struct timespec stamp;
        if (clock_gettime(CLOCK_REALTIME,&stamp)) return STALE;
        time_t now=stamp.tv_sec;
        if (now<=0 || (uint64_t)now<table->clock || table->revision==UINT64_MAX) return STALE;
        LeaseSource src;
        FILE *file=source_open(&src,generation);
        LeaseTable fresh={0};
        enum LeaseResult result=lease_update(&fresh,file,0xc0000201u,table->revision+1,now);
        if (!source_finish(&src) || result!=LEASE_OK) fresh.count=0;
        bool changed=initial || rc || fresh.count!=table->count;
        for (size_t i=0;!changed && i<fresh.count;i++) {
            const Lease *a=&fresh.items[i],*b=&table->items[i];
            changed=a->expires!=b->expires || a->address!=b->address ||
                a->conflict!=b->conflict || memcmp(a->mac,b->mac,6);
        }
        *table=fresh;
        e->now=now;
        if (!changed) continue;
        int status=shaping_refresh(db,candidates,count,e,queues,rules);
        return status ? status : shaping_timer_arm(fd,e);
    }
}
