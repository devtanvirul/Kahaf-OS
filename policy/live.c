#define _GNU_SOURCE
#include "live.h"
#include "traffic_state.h"
#include "../native/status.h"
#include <fcntl.h>
#include <openssl/crypto.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define FRESH "monitor-new"
enum { ROW=11, BUSY=ROW+10, NO_ROOM=7, JITTER=120 };
static const Monitor standard={3,300,MONITOR_ALL};

static void put(unsigned char *p,int bytes,uint64_t v)
{
    if (bytes<8 && v>>(8*bytes)) v=(1ULL<<(8*bytes))-1;
    for (int i=bytes;i--;v>>=8) p[i]=(unsigned char)v;
}

bool monitor_valid(const Monitor *m)
{
    return m->interval>=LIVE_LEAST && m->interval<=LIVE_MOST && m->history>=HISTORY_LEAST &&
        m->history<=HISTORY_MOST && m->history>=LIVE_FEW*m->interval &&
        m->history<=LIVE_POINTS*m->interval && m->flags<=MONITOR_ALL;
}

void monitor_read(Monitor *out)
{
    char text[64];
    struct stat st;
    Monitor m;
    int used=0;
    *out=standard;
    int fd=open(MONITOR_NAME,O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC);
    if (fd<0) return;
    ssize_t n=!fstat(fd,&st) && S_ISREG(st.st_mode) && st.st_uid==geteuid() && !(st.st_mode&0077) ?
        read(fd,text,sizeof text-1) : -1;
    close(fd);
    if (n<=0) return;
    text[n]=0;
    if (sscanf(text,"kahaf-monitor 1 %4d %4d %2u%n",&m.interval,&m.history,&m.flags,&used)==3 &&
        !strcmp(text+used,"\n") && monitor_valid(&m)) *out=m;
}

bool monitor_save(const Monitor *m)
{
    char text[64];
    if (!monitor_valid(m)) return false;
    int size=snprintf(text,sizeof text,"kahaf-monitor 1 %d %d %u\n",m->interval,m->history,m->flags);
    unlink(FRESH);
    int fd=open(FRESH,O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW|O_CLOEXEC,0600);
    if (fd<0) return false;
    bool ok=write(fd,text,(size_t)size)==size && !fsync(fd);
    if (close(fd)) ok=false;
    if (!ok || rename(FRESH,MONITOR_NAME)) { unlink(FRESH); return false; }
    int dir=open(".",O_RDONLY|O_DIRECTORY|O_CLOEXEC);
    if (dir>=0) { (void)!fsync(dir); close(dir); }
    return true;
}

static const Monitor *monitor(LiveView *v)
{
    if (!v->loaded) monitor_read(&v->monitor);
    v->loaded=true;
    return &v->monitor;
}

/* Reads the interface at most once in an interval, whoever asks. */
static void internet(LiveView *v,const char *name,int64_t now)
{
    int64_t past=now-v->taken,wanted=1000*(int64_t)v->monitor.interval;
    bool same=v->link>=LIVE_FIRST && v->link<=LIVE_READY && !strcmp(v->wan,name);
    /* After a pause the average would hide what happens now. Start again. */
    bool usable=same && past>=0 && past<=3*wanted+3000;
    if (usable && past<(v->link==LIVE_FIRST && wanted>1000 ? 1000 : wanted)-JITTER) return;
    uint64_t rx,tx;
    v->serial=v->serial==UINT32_MAX ? 1 : v->serial+1;
    snprintf(v->wan,sizeof v->wan,"%s",name);
    if (!*name) { v->link=LIVE_UNSET; return; }
    if (!status_counters(name,&rx,&tx)) { v->link=LIVE_UNREADABLE; return; }
    v->link=usable && past && rx>=v->rx && tx>=v->tx ? LIVE_READY : LIVE_FIRST;
    v->down=v->link==LIVE_READY ? rx-v->rx : 0;
    v->up=v->link==LIVE_READY ? tx-v->tx : 0;
    v->elapsed=v->link==LIVE_READY ? (uint32_t)past : 0;
    v->rx=rx;
    v->tx=tx;
    v->taken=now;
}

static size_t rows(const LiveState *s,size_t at,unsigned char *out)
{
    unsigned char *p=out+LIVE_HEAD,*end=out+LIVE_REPLY-1; /* The last byte ends the rows. */
    for (;at<s->count;at++) {
        const LiveRow *r=&s->rows[at];
        bool first=r->up==LIVE_WAITING,active=!first && (r->up || r->down);
        if (r->owner>UINT32_MAX) continue;
        if (p+(active ? BUSY : ROW)>end) return at;
        p[0]=first ? 3 : active ? 2 : 1;
        memcpy(p+1,r->mac,6);
        put(p+7,4,r->owner);
        if (active) { put(p+11,5,r->up); put(p+16,5,r->down); }
        p+=active ? BUSY : ROW;
    }
    return 0;
}

size_t live_request(LiveView *v,const char *wan,const char *runtime,Admin *admin,
                    const unsigned char *in,size_t n,unsigned char *out,int64_t now)
{
    out[0]=4;
    if (n!=72) return 1;
    Ticket t;
    memcpy(&t,in+2,sizeof t);
    bool allowed=admin_valid(admin,&t,now);
    OPENSSL_cleanse(&t,sizeof t);
    if (!allowed) { out[0]=2; return 1; }
    uint32_t serial=(uint32_t)in[66]<<24|(uint32_t)in[67]<<16|(uint32_t)in[68]<<8|in[69];
    size_t at=(size_t)in[70]<<8|in[71];
    /* A newer reading replaced the one of this page. The caller starts again. */
    if (at && (!v->ready || serial!=v->devices.serial || at>=v->devices.count)) { out[0]=1; return 1; }
    if (!at && serial) return 1;
    const Monitor *m=monitor(v);
    int64_t clock=live_now();
    TrafficState state;
    memset(out,0,LIVE_REPLY);
    out[1]=(unsigned char)m->flags;
    put(out+2,2,(uint64_t)m->interval);
    put(out+4,2,(uint64_t)m->history);
    if (!(m->flags&MONITOR_ON)) return LIVE_REPLY;
    traffic_state_read(runtime,&state);
    out[6]=(unsigned char)state.mode;
    if (!at) {
        internet(v,wan,clock);
        bool counted=(m->flags&(MONITOR_CUSTOMERS|MONITOR_DEVICES)) && state.mode==TRAFFIC_RECORDING;
        if (counted && (clock<v->asked || clock-v->asked>=1000)) {
            (void)live_want(runtime,m->interval);
            v->asked=clock;
        }
        v->ready=counted && live_read(runtime,&v->devices) && v->devices.stamp<=clock &&
            clock-v->devices.stamp<=3000*(int64_t)m->interval+3000;
    }
    out[8]=(unsigned char)v->link;
    put(out+9,4,v->serial);
    if (v->link==LIVE_READY || v->link==LIVE_FIRST) {
        put(out+13,4,(uint64_t)(clock-v->taken));
        put(out+17,4,v->elapsed);
        put(out+21,6,v->down);
        put(out+27,6,v->up);
    }
    if (!v->ready) return LIVE_REPLY;
    const LiveState *s=&v->devices;
    out[7]=s->settling!=0;
    put(out+33,4,s->serial);
    put(out+37,4,(uint64_t)(clock>s->stamp ? clock-s->stamp : 0));
    put(out+41,4,s->elapsed);
    put(out+45,2,s->count);
    put(out+47,2,rows(s,at,out));
    return LIVE_REPLY;
}

size_t monitor_request(LiveView *v,Admin *admin,const unsigned char *in,size_t n,
                       unsigned char *out,int64_t now)
{
    out[0]=4;
    if (n!=72 || in[66]<1 || in[66]>2) return 1;
    Ticket t;
    memcpy(&t,in+2,sizeof t);
    bool allowed=admin_authorized(admin,&t,now);
    OPENSSL_cleanse(&t,sizeof t);
    if (!allowed) { out[0]=2; return 1; }
    const Monitor *m=monitor(v);
    if (in[66]==2) {
        Monitor next={in[67]<<8|in[68],in[69]<<8|in[70],in[71]};
        if (!monitor_valid(&next)) return 1;
        /* Flash is written only for a real change. */
        if ((next.interval!=m->interval || next.history!=m->history || next.flags!=m->flags) &&
            !monitor_save(&next)) { out[0]=NO_ROOM; return 1; }
        v->monitor=next;
    }
    out[0]=0;
    put(out+1,2,(uint64_t)m->interval);
    put(out+3,2,(uint64_t)m->history);
    out[5]=(unsigned char)m->flags;
    out[6]=m->interval==standard.interval && m->history==standard.history && m->flags==standard.flags;
    return MONITOR_REPLY;
}
