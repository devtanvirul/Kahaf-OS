#define _POSIX_C_SOURCE 200809L
/* The unprivileged side. It decides which registered devices may pass.
 *
 * registry_access is the only rule: active, free and grace pass. Blocked,
 * expired and unregistered devices do not. A failed read never changes the
 * rules that are in place. */
#include "decide.h"
#include "../backend/registry.h"
#include "../policy/clock.h"
#include "../policy/rates.h"
#include "../traffic/follow.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

enum { PATIENCE=10, DHAKA=21600 };

/* Log a condition once, until it changes. No customer data. */
__attribute__((format(printf,2,3)))
static void say(Decider *d,const char *format,...)
{
    char text[sizeof d->said];
    va_list args;
    va_start(args,format);
    vsnprintf(text,sizeof text,format,args);
    va_end(args);
    if (!strcmp(text,d->said)) return;
    memcpy(d->said,text,sizeof text);
    fprintf(stderr,"kahaf-policy: %s\n",text);
}

/* Zero for a time that cannot be right. */
static int dhaka(int64_t wall)
{
    time_t local=(time_t)(wall+DHAKA);
    struct tm t;
    if (wall<1767225600 || wall>=4102444800LL || !gmtime_r(&local,&t)) return 0; /* 2026 to 2099 */
    return (t.tm_year+1900)*10000+(t.tm_mon+1)*100+t.tm_mday;
}

/* An account with a record later than today is judged on the day of that
 * record. So one wrong date can neither cut this customer nor the others. */
static int access_of(sqlite3 *db,const char *mac,int day,enum Access *out)
{
    int rc=registry_access(db,mac,day,out);
    if (rc!=CLOCK_BACK) return rc;
    sqlite3_stmt *q=NULL;
    sqlite3_int64 own=0;
    if (sqlite3_prepare_v2(db,"SELECT max(c.day,(SELECT max(day) FROM ledger WHERE id=c.id)) "
        "FROM device d JOIN customer c ON c.id=d.owner WHERE d.mac=?",-1,&q,NULL)) return DB_ERROR;
    if (!sqlite3_bind_text(q,1,mac,-1,SQLITE_STATIC) && sqlite3_step(q)==SQLITE_ROW)
        own=sqlite3_column_int64(q,0);
    if (sqlite3_finalize(q) || own<=day) return DB_ERROR;
    return registry_access(db,mac,(int)own,out);
}

static bool pack(const char *hex,unsigned char out[6])
{
    for (int i=0;i<12;i++) {
        const char *digits="0123456789ABCDEF",*at=hex[i] ? strchr(digits,hex[i]) : NULL;
        if (!at) return false;
        out[i/2]=(unsigned char)(i%2 ? out[i/2]*16+(at-digits) : at-digits);
    }
    return true;
}

static int limits(sqlite3 *db,sqlite3_int64 owner,Pass *p)
{
    Rates r;
    int rc=rates_latest(db,owner,&r);
    if (!rc) { p->down=(uint16_t)r.down; p->up=(uint16_t)r.up; p->priority=(unsigned char)r.priority; }
    return rc;
}

/* Walk by key, so that no statement stays open across a decision. */
static bool evaluate(Decider *d,int day,bool exact)
{
    sqlite3_int64 last=0;
    size_t count=0,late=0;
    uint32_t denied=0;
    bool room=true;
    sqlite3_stmt *q=NULL;
    int rc=sqlite3_prepare_v2(d->registry,"SELECT d.id,d.mac,d.owner FROM device d JOIN customer c "
        "ON c.id=d.owner WHERE d.id>? AND d.mac IS NOT NULL AND c.retired=0 ORDER BY d.id LIMIT 1",
        -1,&q,NULL);
    while (!rc && !(rc=sqlite3_bind_int64(q,1,last)) && (rc=sqlite3_step(q))==SQLITE_ROW) {
        const unsigned char *text=sqlite3_column_text(q,1);
        char mac[13]="";
        if (text && sqlite3_column_bytes(q,1)==12) memcpy(mac,text,13);
        last=sqlite3_column_int64(q,0);
        sqlite3_int64 owner=sqlite3_column_int64(q,2);
        rc=sqlite3_reset(q);
        enum Access access=DENY;
        Pass p={.key=(uint64_t)last,.group=(uint64_t)owner};
        if (rc || !pack(mac,p.mac) || access_of(d->registry,mac,day,&access) ||
            limits(d->registry,owner,&p)) { rc=SQLITE_ERROR; break; }
        /* No single device sends from a group or empty address. */
        bool usable=!(p.mac[0]&1) && strcmp(mac,"000000000000");
        if (usable && access==NOTICE_ONLY && d->keep) {
            denied++;
            d->ended[late++]=(Pass){.key=p.key,.group=p.group,.late=1};
            memcpy(d->ended[late-1].mac,p.mac,6);
            if (late==GATE_MAX) late--;
        } else if (!usable || (access!=ALLOW && access!=ALLOW_GRACE)) denied++;
        else if (count==GATE_MAX) { room=false; break; }
        else {
            /* The days are counted only with a clock that is right, and so is the reminder. */
            p.grace=exact && access==ALLOW_GRACE;
            d->next[count++]=p;
        }
    }
    sqlite3_finalize(q);
    d->excess=!room;
    if (rc!=SQLITE_DONE || !room) return false;
    uint32_t allowed=(uint32_t)count;
    /* Whoever has internet comes first when there are too many. */
    if (late>GATE_MAX-count) late=GATE_MAX-count;
    memcpy(d->next+count,d->ended,late*sizeof *d->ended);
    count+=late;
    d->late=late;
    if (!d->known || count!=d->count || memcmp(d->rows,d->next,count*sizeof *d->next)) d->pending=true;
    memcpy(d->rows,d->next,count*sizeof *d->next);
    d->count=count;
    d->known=true;
    d->state.allowed=allowed;
    d->state.denied=denied;
    d->state.day=(uint32_t)day;
    return true;
}

/* Follows changes of the file, the date and the clock state. */
static bool read_registry(Decider *d,int64_t wall,bool synced)
{
    sqlite3_int64 version;
    if (!follow_billing(&d->registry,&d->file,&d->version) ||
        follow_number(d->registry,"PRAGMA data_version",&version)) return false;
    bool changed=version!=d->version;
    /* Stays -1 until this version has been evaluated completely. */
    d->version=-1;
    if (changed && (d->latest=clock_latest(d->registry))<0) return false;
    int today=dhaka(wall);
    int clock=clock_state(synced && today,today,d->latest);
    int day=clock==CLOCK_UNSET ? d->latest : today;
    if ((changed || day!=d->day || clock!=d->clock || d->keep!=d->kept) && !evaluate(d,day,clock==CLOCK_READY)) return false;
    d->version=version;
    d->kept=d->keep;
    d->day=day;
    d->clock=clock;
    return true;
}

void decide_step(Decider *d)
{
    int64_t wall,boot;
    bool synced,offload=false;
    uint32_t share=0;
    if (!d->probe.clock(d->probe.context,&wall,&boot,&synced)) return;
    bool readable=read_registry(d,wall,synced);
    if (readable) { d->good=boot; d->excess=false; }
    else follow_close(&d->registry);
    enum GateResult rc=GATE_OK;
    if (d->known) {
        rc=d->pending || !d->state.installed ? GATE_LOST : d->probe.check(d->probe.context,&offload,&share);
        if (rc==GATE_LOST) {
            if (d->state.installed && !d->pending) say(d,"the rules were changed or removed. Installing them again");
            rc=d->probe.set(d->probe.context,d->rows,d->count,&offload,&share);
        }
        d->pending=rc!=GATE_OK;
    }
    d->state.beat=boot;
    d->state.installed=d->known && !rc;
    d->state.share=d->state.installed ? share : 0;
    if (rc) {
        d->state.mode=ACCESS_RULES;
        say(d,"nft cannot install the rules on the customer interface. Will retry");
    } else if (!readable && (!d->known || boot-d->good>=PATIENCE)) {
        /* The writer or a restore may hold the file for a moment. */
        d->state.mode=ACCESS_STORAGE;
        if (d->excess) say(d,"more than %d devices may use the internet. The last rules stay in place",GATE_MAX);
        else say(d,"billing.db cannot be used. The last rules stay in place");
    } else if (d->known) {
        d->state.mode=offload ? ACCESS_OFFLOAD : d->clock!=CLOCK_READY ? ACCESS_CLOCK : ACCESS_ACTIVE;
        say(d,"%u devices allowed, %u registered devices blocked%s",(unsigned)d->state.allowed,
            (unsigned)d->state.denied,offload ? ". Flow offloading is on, so blocks are not reliable" :
            d->clock==CLOCK_UNSET ? ". The clock is not set. Using the newest recorded date" :
            d->clock==CLOCK_EARLY ? ". The clock is earlier than the newest record" : "");
    }
}

void decide_stop(Decider *d) { follow_close(&d->registry); }
