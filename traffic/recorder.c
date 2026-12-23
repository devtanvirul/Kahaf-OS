#define _POSIX_C_SOURCE 200809L
/* The unprivileged side. It decides what to count and stores the readings.
 *
 * One batch of all devices is stored every five minutes, at each Dhaka
 * midnight and when a device changes. A device gets a fresh counter and a new
 * epoch whenever continuity is in doubt: first start, restart, lost table,
 * smaller counter, new MAC or missed midnight. What passed in between is not
 * estimated. usage_commit marks the affected days as incomplete. */
#include "recorder.h"
#include "follow.h"
#include "../policy/usage_store.h"
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define LEDGER "usage.db"
#define FRESH "usage-new.db"
#ifndef TRAFFIC_PERIOD /* Shorter only in tests/traffic_service.sh. */
#define TRAFFIC_PERIOD 300
#define TRAFFIC_SETTLE 30
#define TRAFFIC_VERIFY 60
#endif
enum {
    PERIOD=TRAFFIC_PERIOD, /* between stored batches */
    SETTLE=TRAFFIC_SETTLE, /* between batches caused by device changes */
    VERIFY=TRAFFIC_VERIFY, /* between checks that the counters are still ours */
    QUIET=5,               /* leave this much time before midnight */
    TIDY=21600,            /* between looks for history to remove */
    JUMP=300,              /* larger clock steps need a new synchronization */
    DAY=86400, DHAKA=21600
};

/* Log a condition once, until it changes. Device numbers only. */
__attribute__((format(printf,2,3)))
static void say(Recorder *r,const char *format,...)
{
    char text[sizeof r->said];
    va_list args;
    va_start(args,format);
    vsnprintf(text,sizeof text,format,args);
    va_end(args);
    if (!strcmp(text,r->said)) return;
    memcpy(r->said,text,sizeof text);
    fprintf(stderr,"kahaf-traffic: %s\n",text);
}

/* Build under another name, so a reader never sees a half-made store and an
 * interruption leaves nothing that looks like one. Never replaces a file. */
static bool create(void)
{
    struct stat st;
    sqlite3 *db=NULL;
    if ((unlink(FRESH "-journal") && errno!=ENOENT) || (unlink(FRESH) && errno!=ENOENT) ||
        !follow_open(FRESH,SQLITE_OPEN_READWRITE|SQLITE_OPEN_CREATE,&db)) return false;
    bool ok=!schedule_init(db) && usage_upgrade(db) && usage_current(db);
    if (sqlite3_close(db)) ok=false;
    /* Only a trusted, single collector writes here. */
    if (ok) ok=lstat(LEDGER,&st) && errno==ENOENT && !rename(FRESH,LEDGER);
    int dir=open(".",O_RDONLY|O_DIRECTORY|O_CLOEXEC);
    if (dir<0 || fsync(dir)) ok=false;
    if (dir>=0) close(dir);
    if (!ok) unlink(FRESH);
    return ok;
}

static bool open_ledger(Recorder *r)
{
    struct stat st;
    if (r->ledger && follow_same(LEDGER,&r->ledger_file)) return true;
    follow_close(&r->ledger);
    r->counting=r->held=false;
    r->count=0;
    if (lstat(LEDGER,&st) && (errno!=ENOENT || !create())) return false;
    if (!follow_private(LEDGER,&r->ledger_file) ||
        !follow_open(LEDGER,SQLITE_OPEN_READWRITE,&r->ledger)) return false;
    if (follow_same(LEDGER,&r->ledger_file) && usage_current(r->ledger) &&
        !follow_number(r->ledger,"SELECT coalesce(max(stamp),0) FROM usage_source",&r->last)) {
        r->state.stamp=r->last;
        return true;
    }
    follow_close(&r->ledger);
    return false;
}

/* Payments also change the file. Only a different set of bindings matters. */
static int bindings(Recorder *r)
{
    sqlite3_int64 version;
    int rc=follow_number(r->registry,"PRAGMA data_version",&version);
    if (rc || version==r->version) return rc;
    sqlite3_stmt *q=NULL;
    uint64_t hash=14695981039346656037ULL;
    rc=sqlite3_prepare_v2(r->registry,"SELECT printf('%d %d %s %d;',d.id,d.owner,d.mac,"
        "(SELECT max(version) FROM audit WHERE owner=d.owner AND device_id=d.id)) FROM device d "
        "JOIN customer c ON c.id=d.owner WHERE d.mac IS NOT NULL AND c.retired=0 ORDER BY d.id",
        -1,&q,NULL);
    while (!rc && (rc=sqlite3_step(q))==SQLITE_ROW) {
        const unsigned char *text=sqlite3_column_text(q,0);
        rc=text ? SQLITE_OK : SQLITE_NOMEM;
        while (text && *text) hash=(hash^*text++)*1099511628211ULL;
    }
    sqlite3_finalize(q);
    if (rc!=SQLITE_DONE) return rc;
    if (hash!=r->bound) r->changed=true;
    r->bound=hash;
    r->version=version;
    return SQLITE_OK;
}

/* Stop counting and forget the counters. Stored history is not touched. */
static void abandon(Recorder *r,enum TrafficMode why)
{
    if (r->counting) r->probe.set(r->probe.context,true,NULL,0);
    r->counting=r->held=false;
    r->count=0;
    r->state.mode=why;
    r->state.recording=0;
}

static bool trusted(Recorder *r,int64_t wall,int64_t boot,bool synced)
{
    int64_t offset=wall-boot;
    /* An established clock survives a lost time server, but not a big jump. */
    bool steady=r->trusted && offset-r->offset<JUMP && r->offset-offset<JUMP;
    r->trusted=wall>=1767225600 && wall<4102444800LL && (synced || steady); /* 2026 */
    if (r->trusted) r->offset=offset;
    return r->trusted;
}

typedef struct { sqlite3_int64 customer,binding; uint64_t epoch; bool retired; } Cursor;

static int cursor(sqlite3 *db,sqlite3_int64 device,Cursor *out)
{
    sqlite3_stmt *q=NULL;
    int rc=sqlite3_prepare_v2(db,"SELECT customer,binding,epoch,"
        "EXISTS(SELECT 1 FROM usage_retired r WHERE r.device=c.device) "
        "FROM usage_cursor c JOIN usage_source USING(device) WHERE c.device=?",-1,&q,NULL);
    if (!rc) rc=sqlite3_bind_int64(q,1,device);
    if (!rc) rc=sqlite3_step(q);
    *out=(Cursor){0};
    if (rc==SQLITE_ROW)
        *out=(Cursor){sqlite3_column_int64(q,0),sqlite3_column_int64(q,1),
                      (uint64_t)sqlite3_column_int64(q,2),sqlite3_column_int(q,3)};
    sqlite3_finalize(q);
    return rc==SQLITE_ROW || rc==SQLITE_DONE ? SQLITE_OK : rc;
}

static void mismatch(Recorder *r,sqlite3_int64 device,const char *why)
{
    r->state.mismatched++;
    if (r->state.mismatched==1)
        say(r,"device %lld is not recorded: %s",(long long)device,why);
}

/* Continue a stream only if it is the same device, binding and MAC and its
 * counter has not gone back. Otherwise start again from zero. */
static void place(Recorder *r,const Stream *want,uint64_t epoch,const Reading *rows,size_t count)
{
    Stream *s=&r->next[r->planned];
    *s=*want;
    for (size_t i=0;r->counting && i<r->count;i++) {
        const Stream *old=&r->streams[i];
        if (old->device!=s->device || old->owner!=s->owner || old->binding!=s->binding ||
            strcmp(old->mac,s->mac) || old->epoch!=epoch || !old->sequence) continue;
        for (size_t k=0;k<count;k++) if (rows[k].key==old->key &&
            rows[k].up>=old->up && rows[k].down>=old->down) {
            *s=*old;
            s->sequence++;
            s->up=rows[k].up;
            s->down=rows[k].down;
            r->planned++;
            return;
        }
    }
    s->key=++r->key;
    s->epoch=epoch+1;
    s->sequence=1;
    s->up=s->down=0;
    r->planned++;
}

/* Devices with an open history first, so that admitting a new device can
 * never push an existing one out of the batch. */
static int plan(Recorder *r,int64_t stamp,const Reading *rows,size_t count)
{
    static const char sql[]="SELECT d.id,d.owner,d.mac,a.version,a.day FROM device d "
        "JOIN customer c ON c.id=d.owner JOIN audit a ON a.owner=d.owner AND a.version="
        "(SELECT max(version) FROM audit WHERE owner=d.owner AND device_id=d.id) "
        "WHERE d.mac IS NOT NULL AND c.retired=0 AND a.new_mac=d.mac ORDER BY d.id";
    time_t local=(time_t)(stamp+DHAKA-1);
    struct tm t;
    if (!gmtime_r(&local,&t)) return SQLITE_RANGE;
    bool boundary=!((stamp+DHAKA)%DAY);
    r->later=false;
    int today=(t.tm_year+1900)*10000+(t.tm_mon+1)*100+t.tm_mday;
    r->planned=0;
    r->state.mismatched=r->state.excess=0;
    for (int known=1;known>=0;known--) {
        sqlite3_stmt *q=NULL;
        int rc=sqlite3_prepare_v2(r->registry,sql,-1,&q,NULL);
        while (!rc && (rc=sqlite3_step(q))==SQLITE_ROW) {
            Stream s={.device=sqlite3_column_int64(q,0),.owner=sqlite3_column_int64(q,1),
                      .binding=sqlite3_column_int64(q,3)};
            const unsigned char *mac=sqlite3_column_text(q,2);
            Cursor c;
            if (!mac || sqlite3_column_bytes(q,2)!=12) { rc=SQLITE_CORRUPT; break; }
            memcpy(s.mac,mac,13);
            if ((rc=cursor(r->ledger,s.device,&c))) break;
            if (!!c.customer!=known) continue;
            if (sqlite3_column_int(q,4)>today)
                mismatch(r,s.device,"its record is dated after the router clock");
            else if (c.retired)
                mismatch(r,s.device,"its usage history was closed. Remove and add the device again");
            else if (known && (c.customer!=s.owner || c.binding>s.binding))
                mismatch(r,s.device,"restored records do not match its usage history. "
                         "Restore the later records, or remove and add the device again");
            else if (r->planned==METER_MAX) r->state.excess++;
            /* A first reading exactly at midnight would open a row for yesterday. */
            else if (!known && boundary) r->later=true;
            else place(r,&s,c.epoch,rows,count);
        }
        sqlite3_finalize(q);
        if (rc!=SQLITE_DONE) return rc ? rc : SQLITE_ERROR;
    }
    if (r->state.excess && !r->state.mismatched) say(r,"%u devices over the limit of %d are not recorded",
                             (unsigned)r->state.excess,METER_MAX);
    return SQLITE_OK;
}

/* Close detached devices. Their last few minutes are lost and marked. */
static int detach(Recorder *r)
{
    sqlite3_int64 gone[METER_MAX];
    size_t count=0;
    sqlite3_stmt *q=NULL;
    int rc=sqlite3_prepare_v2(r->ledger,"SELECT device FROM usage_cursor "
        "WHERE device NOT IN (SELECT device FROM usage_retired)",-1,&q,NULL);
    while (!rc && (rc=sqlite3_step(q))==SQLITE_ROW) {
        sqlite3_int64 id=sqlite3_column_int64(q,0);
        size_t i=0;
        while (i<r->planned && r->next[i].device!=id) i++;
        if (i==r->planned && count<METER_MAX) gone[count++]=id;
        rc=SQLITE_OK;
    }
    sqlite3_finalize(q);
    if (rc!=SQLITE_DONE) return rc;
    for (size_t i=0;i<count;i++) {
        rc=usage_retire_detached(r->ledger,r->registry,gone[i]);
        if (rc==SQLITE_CONSTRAINT || rc==SQLITE_NOTFOUND) {
            sqlite3_stmt *seen=NULL;
            sqlite3_int64 bound=0;
            /* Devices refused in plan() are already counted and explained. */
            rc=sqlite3_prepare_v2(r->registry,"SELECT 1 FROM device JOIN customer c ON c.id=owner "
                "WHERE device.id=? AND mac IS NOT NULL AND c.retired=0",-1,&seen,NULL);
            if (!rc) rc=sqlite3_bind_int64(seen,1,gone[i]);
            if (!rc) bound=sqlite3_step(seen)==SQLITE_ROW;
            sqlite3_finalize(seen);
            if (!rc && !bound) mismatch(r,gone[i],"it is missing from the restored records. "
                                        "Its usage history is kept");
        }
        if (rc) return rc;
    }
    return SQLITE_OK;
}

static bool pack(const char *hex,unsigned char out[6])
{
    for (int i=0;i<12;i++) {
        const char *digits="0123456789ABCDEF",*at=hex[i] ? strchr(digits,hex[i]) : NULL;
        if (!at) return false;
        if (i%2) out[i/2]=(unsigned char)(out[i/2]*16+(at-digits));
        else out[i/2]=(unsigned char)(at-digits);
    }
    return true;
}

static enum MeterResult arrange(Recorder *r)
{
    Station rows[METER_MAX]={0};
    bool same=r->counting && r->planned==r->count;
    for (size_t i=0;i<r->planned;i++) {
        rows[i].key=r->next[i].key;
        if (!pack(r->next[i].mac,rows[i].mac)) return METER_FAILED;
        if (same) same=r->next[i].sequence!=1;
    }
    return same ? METER_OK : r->probe.set(r->probe.context,!r->counting,rows,r->planned);
}

/* What this batch adds, for the charts. It can fail without touching totals. */
static void by_hour(Recorder *r,int64_t boot)
{
    /* The reading at the end of a part can be a second late. */
    int64_t stamp=r->batch.stamp,began=r->last>stamp-PERIOD ? r->last : stamp-PERIOD;
    hours_batch(&r->hours,began,boot);
    for (size_t i=0;i<r->planned;i++) for (size_t k=0;r->next[i].sequence>1 && k<r->count;k++) {
        const Stream *s=&r->next[i],*old=&r->streams[k];
        if (old->key==s->key) hours_add(&r->hours,s->owner,s->up-old->up,s->down-old->down);
    }
    bool saved=hours_save(&r->hours,boot,stamp>=hours_end(began));
    if (!saved && !r->hourless) fprintf(stderr,"kahaf-traffic: cannot write usage by hour. Totals are not affected\n");
    r->hourless=!saved;
}

/* Store the held batch. A busy or full store loses nothing yet, because the
 * counters keep running. A changed binding makes the batch unusable. */
static bool store(Recorder *r,int64_t boot)
{
    int rc=r->batch.count ? usage_commit(r->ledger,r->registry,&r->batch) : SQLITE_OK;
    if (!rc) {
        if (r->batch.count) by_hour(r,boot);
        memcpy(r->streams,r->next,r->planned*sizeof *r->next);
        r->count=r->planned;
        if (r->batch.count) r->last=r->batch.stamp;
        r->held=false;
        r->state.stamp=r->last;
        r->state.recording=(uint32_t)r->count;
        r->state.mode=r->count ? TRAFFIC_RECORDING : TRAFFIC_EMPTY;
        if (!r->state.mismatched && !r->state.excess)
            say(r,r->count ? "recording %u devices" : "no registered devices (%u)",(unsigned)r->count);
        return true;
    }
    r->held=rc==SQLITE_BUSY || rc==SQLITE_FULL || rc==SQLITE_IOERR || rc==SQLITE_CANTOPEN;
    r->retry=boot+(rc==SQLITE_BUSY ? 5 : PERIOD);
    if (r->held) {
        if (rc!=SQLITE_BUSY) {
            r->state.mode=TRAFFIC_STORAGE;
            say(r,"cannot write usage.db (code %d). Will retry",rc);
        }
    } else {
        abandon(r,TRAFFIC_STORAGE);
        r->retry=boot+(rc==SQLITE_CONSTRAINT ? SETTLE : PERIOD);
        r->changed=true;
        say(r,"batch refused (code %d). Counting starts again",rc);
    }
    return false;
}

static void lost(Recorder *r,enum MeterResult why)
{
    r->retry=r->state.beat+(why==METER_LOST ? 1 : SETTLE);
    if (why==METER_OFFLOAD) {
        abandon(r,TRAFFIC_OFFLOAD);
        say(r,"flow offloading is active, so counters would be wrong. Not recording");
    } else {
        abandon(r,TRAFFIC_COUNTERS);
        if (why==METER_LOST) say(r,"the counter table was changed or removed. Counting starts again");
        else say(r,"cannot install the counters. Check the customer interface and nftables");
    }
}

static int64_t midnight(int64_t after) { return ((after+DHAKA)/DAY+1)*DAY-DHAKA; }

/* Read the counters, compare with the registry, change the counters and store. */
static void sample(Recorder *r,int64_t wall,int64_t boot)
{
    Reading rows[METER_MAX];
    size_t count=0;
    int64_t stamp=wall;
    if (r->counting && r->count) {
        enum MeterResult rc=r->probe.read(r->probe.context,rows,&count);
        r->checked=boot;
        if (rc) { lost(r,rc); return; }
        int64_t boundary=midnight(r->last),after,b;
        bool synced;
        if (!r->probe.clock(r->probe.context,&after,&b,&synced) || wall>boundary ||
            (wall==boundary ? after<wall || after>wall+1 : after>=boundary)) {
            /* A reading across midnight cannot be split between two days. */
            say(r,"the midnight reading was missed. Counting starts again");
            abandon(r,TRAFFIC_COUNTERS);
        }
    }
    if (!r->count && !((stamp+DHAKA)%DAY)) { r->retry=boot+1; return; }
    if (stamp<=r->last) return;
    int rc=plan(r,stamp,rows,count);
    if (!rc) rc=detach(r);
    if (rc) {
        r->retry=boot+(rc==SQLITE_BUSY ? 1 : SETTLE);
        if (rc!=SQLITE_BUSY) {
            r->state.mode=TRAFFIC_STORAGE;
            say(r,"cannot read the stored records (code %d). Will retry",rc);
        }
        return;
    }
    enum MeterResult set=arrange(r);
    if (set) {
        lost(r,set);
        return;
    }
    r->counting=r->planned>0;
    r->checked=boot;
    r->changed=r->later;
    r->batch.stamp=stamp;
    r->batch.count=r->planned;
    for (size_t i=0;i<r->planned;i++) {
        const Stream *s=&r->next[i];
        r->batch.rows[i]=(Counter){s->device,s->binding,s->mac,s->epoch,s->sequence,s->up,s->down};
    }
    r->held=true;
    store(r,boot);
}

/* Removes the oldest month that the owner no longer wants. Whole days go in one
 * transaction, or reports would find device rows without their account row. */
static void tidy(Recorder *r,int64_t boot)
{
    if (!r->months || boot<r->tidied) return;
    r->tidied=boot+TIDY;
    time_t now=(time_t)r->last+DHAKA;
    struct tm tm;
    sqlite3_stmt *q=NULL;
    if (r->last<=0 || !gmtime_r(&now,&tm)) return;
    int month=(tm.tm_year+1900)*12+tm.tm_mon-r->months,first=0;
    if (sqlite3_prepare_v2(r->ledger,"SELECT coalesce(min(day),0) FROM usage_daily",-1,&q,NULL)==SQLITE_OK &&
        sqlite3_step(q)==SQLITE_ROW) first=sqlite3_column_int(q,0);
    if (sqlite3_finalize(q) || !first) return;
    int oldest=first/10000*12+first/100%100-1;
    if (oldest>=month) return;
    int limit=oldest+1,day=limit/12*10000+(limit%12+1)*100+1;
    char sql[200];
    snprintf(sql,sizeof sql,"BEGIN IMMEDIATE;DELETE FROM usage_daily WHERE day<%d;"
        "DELETE FROM usage_gap WHERE day<%d;COMMIT",day,day);
    int rc=sqlite3_exec(r->ledger,sql,NULL,NULL,NULL);
    if (!sqlite3_get_autocommit(r->ledger)) sqlite3_exec(r->ledger,"ROLLBACK",NULL,NULL,NULL);
    if (rc) { r->tidied=boot+SETTLE; return; }
    fprintf(stderr,"kahaf-traffic: removed history before %d\n",day);
    if (limit<month) r->tidied=boot+QUIET; /* More is waiting. */
}

int64_t recorder_step(Recorder *r)
{
    int64_t wall,boot;
    bool synced;
    if (!r->probe.clock(r->probe.context,&wall,&boot,&synced)) return 0;
    r->state.beat=boot;
    if (!trusted(r,wall,boot,synced)) {
        abandon(r,TRAFFIC_CLOCK);
        say(r,"waiting for a synchronized clock");
        return 0;
    }
    if (boot<r->retry && r->state.mode!=TRAFFIC_RECORDING) return 0;
    if (!open_ledger(r)) {
        abandon(r,TRAFFIC_STORAGE);
        r->retry=boot+SETTLE;
        say(r,"usage.db is unavailable or not recognized. It was left unchanged");
        return 0;
    }
    if (wall<r->last && r->last-wall<=QUIET) return 0;
    if (wall<r->last) {
        abandon(r,TRAFFIC_CLOCK);
        say(r,"the clock is earlier than the last saved reading. Waiting");
        return 0;
    }
    /* The writer may hold the registry for a moment. Counters keep running. */
    if (!follow_billing(&r->registry,&r->registry_file,&r->version) || bindings(r)) {
        follow_close(&r->registry);
        r->state.mode=TRAFFIC_STORAGE;
        r->retry=boot+QUIET;
        say(r,"billing.db cannot be read right now. Will retry");
        return 0;
    }
    if (boot<r->retry) return 0;
    if (r->held) { store(r,boot); return 0; }
    if (!r->counting) {
        if (r->state.mode==TRAFFIC_EMPTY && !r->changed) return 0;
        /* Bound the flash writes when something keeps removing the table. */
        if (r->rebuilt && boot-r->rebuilt<(r->changed ? SETTLE : PERIOD)) return 0;
        sample(r,wall,boot);
        if (r->counting) r->rebuilt=boot;
        return 0;
    }
    r->state.mode=TRAFFIC_RECORDING;
    int64_t boundary=midnight(r->last),due=r->last+PERIOD;
    if (due>boundary-QUIET) due=boundary;
    else if (due>hours_end(r->last)) due=hours_end(r->last);
    /* Settle changes just before midnight so the exact reading can succeed. */
    bool closing=wall>=boundary-2*QUIET && wall<boundary-QUIET;
    if (wall<due && r->changed && wall<boundary-QUIET && wall>r->last &&
        (closing || !r->edited || boot-r->edited>=SETTLE)) {
        r->edited=boot;
        sample(r,wall,boot);
    } else if (wall>=due) {
        sample(r,wall,boot);
    } else if (boot-r->checked>=VERIFY) {
        Reading rows[METER_MAX];
        size_t count;
        enum MeterResult rc=r->probe.read(r->probe.context,rows,&count);
        r->checked=boot;
        if (rc) lost(r,rc);
    } else if (wall<boundary-SETTLE) tidy(r,boot); /* Never near a midnight reading. */
    return due>wall ? due : 0;
}

void recorder_stop(Recorder *r)
{
    int64_t wall,boot;
    bool synced;
    /* One more batch keeps the last minutes. Skip it when a midnight reading
     * is due, since only the exact second may close a day. */
    if (r->held && r->ledger && r->registry && r->probe.clock(r->probe.context,&wall,&boot,&synced))
        store(r,boot);
    if (r->counting && !r->held && r->ledger && r->registry &&
        r->probe.clock(r->probe.context,&wall,&boot,&synced) && trusted(r,wall,boot,synced) &&
        wall>r->last && wall<midnight(r->last) &&
        follow_same(LEDGER,&r->ledger_file) && follow_current(&r->registry_file)) sample(r,wall,boot);
    hours_save(&r->hours,r->state.beat,true);
    follow_close(&r->registry);
    follow_close(&r->ledger);
}
