#define _GNU_SOURCE
#include "live.h"
#include <string.h>

enum { LOOK=1000 };

static const Reading *earlier(const Live *l,uint64_t key,size_t *hint)
{
    for (size_t k=0;k<l->count;k++) {
        size_t i=(*hint+k)%l->count;
        if (l->before[i].key==key) { *hint=i+1; return &l->before[i]; }
    }
    return NULL;
}

static void rest(Live *l,const char *runtime)
{
    if (l->shown) live_clear(runtime);
    l->shown=false;
    l->taken=0;
    l->count=0;
    l->due=0;
}

static bool pack(const char *hex,unsigned char out[6])
{
    static const char digits[]="0123456789ABCDEF";
    memset(out,0,6);
    for (int i=0;i<12;i++) {
        const char *at=hex[i] ? strchr(digits,hex[i]) : NULL;
        if (!at) return false;
        out[i/2]=(unsigned char)(out[i/2]*16+(at-digits));
    }
    return true;
}

/* The devices behind the counters. A held batch already has its new counters. */
static void describe(Live *l,const Recorder *r,size_t count,int64_t now)
{
    const Stream *streams=r->held ? r->next : r->streams;
    size_t known=r->held ? r->planned : r->count,hint=0,at=0;
    LiveState *s=&l->state;
    int64_t elapsed=l->taken ? now-l->taken : 0;
    if (elapsed<=0 || elapsed>UINT32_MAX) elapsed=0;
    s->count=0;
    for (size_t i=0;i<count;i++) {
        const Reading *row=&l->now[i],*old=elapsed ? earlier(l,row->key,&hint) : NULL;
        size_t k=0;
        while (k<known && streams[(at+k)%known].key!=row->key) k++;
        if (k==known) continue;
        at=(at+k)%known;
        LiveRow *out=&s->rows[s->count];
        memset(out,0,sizeof *out);
        if (!pack(streams[at].mac,out->mac)) continue;
        out->owner=(uint64_t)streams[at].owner;
        out->up=out->down=LIVE_WAITING;
        /* A smaller counter is another counter. It has no speed yet. */
        if (old && row->up>=old->up && row->down>=old->down) {
            out->up=row->up-old->up;
            out->down=row->down-old->down;
        }
        s->count++;
        at++;
    }
    s->elapsed=(uint32_t)elapsed;
    s->stamp=now;
    s->settling=r->changed || r->later;
    if (!++s->serial) s->serial=1;
}

int live_step(Live *l,const Recorder *r,const char *runtime,
              enum MeterResult (*peek)(void *,Reading *,size_t *),void *context)
{
    int64_t now=live_now();
    if (now<l->looked || now-l->looked>=LOOK) {
        l->looked=now;
        int interval=live_wanted(runtime);
        if (interval!=l->interval) l->due=0;
        l->interval=interval;
    }
    if (!l->interval || !r->counting) { rest(l,runtime); return LOOK; }
    if (now<l->due) return l->due-now<LOOK ? (int)(l->due-now) : LOOK;
    size_t count=0;
    if (peek(context,l->now,&count) || count>METER_MAX) {
        rest(l,runtime);
        l->due=now+LOOK;
        return LOOK;
    }
    int64_t after=live_now();
    describe(l,r,count,now+(after-now)/2);
    l->taken=l->state.stamp;
    l->count=count;
    memcpy(l->before,l->now,count*sizeof *l->now);
    l->shown=live_write(runtime,&l->state) || l->shown;
    /* Keep the beat, but never catch up on missed readings. */
    l->due=l->due && now-l->due<250 ? l->due+1000*(int64_t)l->interval : now+1000*(int64_t)l->interval;
    return l->interval*1000<LOOK ? l->interval*1000 : LOOK;
}
