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

int shaping_timer_refresh(int fd,sqlite3 *db,const ShapingLease *candidates,size_t count,
                          ShapingEvidence *e,FILE *queues,FILE *rules)
{
    uint64_t fired;
    ssize_t n;
    do n=read(fd,&fired,sizeof fired); while (n<0 && errno==EINTR);
    struct timespec now;
    if (n!=(ssize_t)sizeof fired || !fired || !e ||
        clock_gettime(CLOCK_REALTIME,&now) || now.tv_sec<=0 ||
        (uint64_t)now.tv_sec<e->now) return STALE;
    e->now=(uint64_t)now.tv_sec;
    int rc=shaping_refresh(db,candidates,count,e,queues,rules);
    return rc ? rc : shaping_timer_arm(fd,e);
}
