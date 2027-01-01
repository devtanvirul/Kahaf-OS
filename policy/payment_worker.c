#define _POSIX_C_SOURCE 200809L
#include "payment.h"
#include "../backend/impact.h"
#include "../backend/snapshot.h"
#include "portal_settings.h"
#include <errno.h>
#include <openssl/rand.h>
#include "customer_review.h"
#include <limits.h>
#include "collection.h"
#include "report_service.h"
#include "../native/credentials.h"
#include "../native/refuse.h"
#include <openssl/crypto.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <time.h>
#include <unistd.h>

#ifdef BILLING_WRITER
#ifdef PAYMENT_WRITER_LAB
#error "Select either the packaged writer or the lab writer"
#endif
/* Packaged opt-in writer. It replaces the read-only worker under the same
 * state lock and socket, so the two can never serve one store together. */
#include <signal.h>
#include <fcntl.h>
#include <stdio.h>
#include <openssl/hmac.h>
#include "archive.h"
#include "backups.h"
#include "bot_link.h"
#include "clock.h"
#include "nearby.h"
#include "find.h"
#include "probe.h"
#include "records.h"
#include "cleanup.h"
#include "seen.h"
#include "foreign.h"
#include "guest_code.h"
#include "told.h"
#include "extra.h"
#include "wording.h"
#include "watch.h"
#include "live.h"
#include "switches.h"
#include "totals.h"
#include "device_totals.h"
#include "drive_state.h"
#include "hours.h"
#include "hours_view.h"
#include "preview.h"
#include "../native/status.h"
#include "traffic_state.h"
#include "usage_store.h"
#define USAGE_NAME "usage.db"
#define FILE_NAME "billing.db"
#define ACTION "service"
#else
/* Separate, opt-in lab executable. Never open the report reader's filename. */
#define FILE_NAME "payments-lab.db"
#define ACTION "--isolated-writer"
#endif
enum { PREPARE=9, CONFIRM=10 };
typedef struct {
    PortalSettings settings;
    size_t used;
    int64_t started;
    unsigned char token[16];
    bool ready;
} PortalDraft;
#ifdef BILLING_WRITER
/* A session and what it has under review. The bot of the owner has one of its
 * own, so neither the bot nor the panel ends or disturbs the other. */
typedef struct {
    Admin admin;
    PaymentReview review;
    CustomerReview customer;
    RecordReview records;
    CollectionWalk walk;
    ReportWalk report;
} Desk;
#endif
typedef struct {
    ReportService service;
    ImpactRows extra[2];
    LedgerReview *recovery;
    unsigned char handle[16];
#ifdef BILLING_WRITER
    int slot;
    Archive archive;
    unsigned char transfer[16];
    int64_t moved;
    bool clock_seen;
    StatusLinks links;
    RecordReview records;
    CleanupReview cleanup;
    SeenList seen;
    LiveView live;
    QrDraft qr;
    WordsDraft words;
    TextDraft text;
    ConflictLog conflicts;
    int64_t saved; /* the last look at the daily backup */
    const char *runtime;
    struct stat usage;
    Desk bot;
    Admin other[3];
    bool parallel;
    int64_t waiting; /* the end of the first session while another one is served */
    struct {
        Ticket ticket;
        unsigned char token[16];
        int count,day;
        int64_t deadline;
        PlanEdit rows[PLAN_BATCH_MAX];
    } batch;
    struct {
        Journal row;
        Ticket ticket;
        int64_t deadline;
        unsigned char token[16];
    } adjustment;
    int64_t firmware; /* Until then one file may come. The password was right. */
    Ticket sender;
#endif
    int64_t opened;
    PortalDraft portal;
    PaymentReview review;
    CustomerReview customer;
    CollectionWalk walk;
    struct stat file;
    bool disabled;
} Writer;

static bool same_file(const char *name,const struct stat *old)
{
    struct stat s;
    return !lstat(name,&s) && S_ISREG(s.st_mode) && s.st_uid==geteuid() &&
        !(s.st_mode&0077) && s.st_nlink==1 && s.st_dev==old->st_dev && s.st_ino==old->st_ino;
}

static bool verified(const Writer *w) { return same_file(FILE_NAME,&w->file); }

static int64_t number(const unsigned char *p)
{
    if (*p&128) return -1;
    int64_t value=0;
    for (int i=0;i<8;i++) value=value*256+p[i];
    return value;
}

static void encode(unsigned char *p,int size,uint64_t value)
{
    while (size) {
        p[--size]=(unsigned char)value;
        value>>=8;
    }
}

/* Private writer only. Never send a ticket or approval to a customer.
 * Each continuation must present the preceding random handle and offset. */
static size_t preferences(Writer *w,const unsigned char *in,size_t n,unsigned char *out,int64_t now)
{
    out[0]=4;
    if (n<66) return 1;
    Ticket ticket;
    memcpy(&ticket,in+2,sizeof ticket);
    bool authorized=admin_authorized(&w->service.admin,&ticket,now);
    OPENSSL_cleanse(&ticket,sizeof ticket);
    if (!authorized) { out[0]=2; return 1; }
    PortalDraft *d=&w->portal;
    if (now<d->started || now-d->started>=120) OPENSSL_cleanse(d,sizeof *d);
    sqlite3 *db=w->service.billing;
    if (in[1]==24) {
        if (n!=82 || !d->ready || CRYPTO_memcmp(in+66,d->token,16)) return 1;
        int rc=portal_settings_save(db,&d->settings);
        sqlite3_int64 rev=d->settings.revision;
        OPENSSL_cleanse(d,sizeof *d);
        if (rc) { out[0]=rc==DB_ERROR ? 5 : 4; return 1; }
        out[0]=0;
        encode(out+1,8,rev+1);
        return 9;
    }
    if (n<76) return 1;
    sqlite3_int64 revision=number(in+66);
    size_t offset=(size_t)in[74]*256+in[75];
    PortalSettings current;
    if (portal_settings_read(db,&current)) { out[0]=5; return 1; }
    if (in[1]==22) {
        size_t total=strlen(current.data);
        if (n!=76 || offset>=total || (revision!=current.revision && (offset || revision))) return 1;
        memset(out,0,211);
        encode(out+1,8,current.revision);
        encode(out+9,2,total);
        memcpy(out+11,current.data+offset,total-offset>200 ? 200 : total-offset);
        return 211;
    }
    if (n<94 || n>285 || in[76]>1 || revision!=current.revision ||
        offset+n-93>PORTAL_MAX || memchr(in+93,0,n-93)) return 1;
    if (!offset) {
        static const unsigned char zero[16]={0};
        if (memcmp(in+77,zero,16)) return 1;
        OPENSSL_cleanse(d,sizeof *d);
        d->started=now;
        d->settings.revision=revision;
    } else if (d->ready || offset!=d->used || d->settings.revision!=revision ||
               CRYPTO_memcmp(in+77,d->token,16)) return 1;
    memcpy(d->settings.data+offset,in+93,n-93);
    d->used+=n-93;
    if (in[76]) {
        PortalPrefs view;
        char scratch[PORTAL_MAX+1];
        if (!portal_decode(d->settings.data,scratch,&view)) {
            OPENSSL_cleanse(d,sizeof *d);
            return 1;
        }
        d->ready=true;
    }
    if (RAND_bytes(d->token,16)!=1) {
        OPENSSL_cleanse(d,sizeof *d);
        out[0]=5;
        return 1;
    }
    out[0]=0;
    memcpy(out+1,d->token,16);
    return 17;
}

static size_t collection(Writer *w,unsigned char *in,size_t n,unsigned char *out,
                         int64_t now,int today)
{
    out[0]=4;
    if (n<75) return 1;
    const unsigned char *token=NULL;
    char query[NOTE_BYTES+1]={0};
    if (in[1]==13) {
        if (n<76 || in[75]>1) return 1;
        size_t start=in[75] ? 92u : 76u;
        if (n<=start || n-start>NOTE_BYTES || memchr(in+start,0,n-start)) return 1;
        if (in[75]) token=in+76;
        memcpy(query,in+start,n-start);
    } else if (n==91) token=in+75;
    else if (n!=75) return 1;
    Ticket ticket;
    memcpy(&ticket,in+2,sizeof ticket);
    CollectionPage page;
    int rc=collection_search(query,w->service.billing,&w->service.admin,&ticket,now,today,
        number(in+66),in[74],token,&w->walk,&page);
    OPENSSL_cleanse(&ticket,sizeof ticket);
    if (rc) {
        out[0]=rc==FORBIDDEN ? 2 : rc>0 ? 4 : 5;
        return 1;
    }
    memset(out,0,184);
    out[1]=(unsigned char)page.count;
    out[2]=page.more;
    if (page.more) memcpy(out+3,w->walk.token,16);
    encode(out+19,8,page.collected);
    encode(out+27,8,page.due);
    encode(out+35,8,page.free_plans);
    encode(out+43,8,page.credit);
    encode(out+51,4,today);
    for (int i=0;i<page.count;i++) {
        const CollectionRow *r=&page.rows[i];
        unsigned char *p=out+55+43*i;
        encode(p,8,r->owner);
        encode(p+8,8,r->revision);
        encode(p+16,8,r->amount);
        encode(p+24,8,r->credit);
        encode(p+32,4,r->day);
        encode(p+36,4,r->end);
        p[40]=(unsigned char)r->months;
        p[41]=(unsigned char)r->operation;
        p[42]=(unsigned char)r->reversed;
    }
    return 184;
}

static unsigned decode32(const unsigned char *p)
{
    return (unsigned)p[0]<<24 | (unsigned)p[1]<<16 | (unsigned)p[2]<<8 | p[3];
}

static size_t customer(Writer *w,const unsigned char *in,size_t n,unsigned char *out,
                       int64_t now,int today)
{
    out[0]=4;
    if (n<74 || number(in+66)<0) return 1;
    sqlite3_int64 owner=number(in+66);
    ReportService *s=&w->service;
    Ticket t;
    memcpy(&t,in+2,sizeof t);
    int rc=BAD_INPUT;
    size_t size=1;
    if (in[1]==20 && n==74 && owner) {
        Profile p;
        Rates r;
        rc=admin_authorized(&s->admin,&t,now) ? OK : FORBIDDEN;
        if (!rc) rc=registry_profile(s->billing,owner,&p);
        if (!rc) rc=rates_latest(s->billing,owner,&r);
        if (!rc) {
            uint64_t fields[]={owner,p.version,r.revision,r.down,r.up,r.priority};
            for (size_t i=0;i<6;i++) encode(out+1+i*8,8,fields[i]);
            size=49;
        }
    } else if (in[1]==21 && n==114 && owner && number(in+74)>=0 && number(in+82)>=0 &&
               number(in+90)>=0 && number(in+90)<=9999 && number(in+98)>=0 &&
               number(in+98)<=9999 && number(in+106)>=0 && number(in+106)<=2) {
        Rates r={number(in+82),today,(int)number(in+90),(int)number(in+98),(int)number(in+106)};
        rc=rates_prepare(&w->customer,&s->admin,&t,s->billing,now,owner,number(in+74),r);
        if (!rc) {
            encode(out+1,8,owner);
            memcpy(out+9,w->customer.token,16);
            size=25;
        }
    } else if (in[1]==18 && n==74 && owner) {
        Profile p;
        Entry e;
        rc=admin_authorized(&s->admin,&t,now) ? OK : FORBIDDEN;
        if (!rc) rc=registry_profile(s->billing,owner,&p);
        if (!rc) rc=store_latest(s->billing,owner,&e);
        if (!rc) {
            Plan plan=e.account.plan;
            uint64_t fields[]={owner,p.version,e.account.revision,plan.fee,plan.credit,
                (uint64_t)plan.end,(uint64_t)billing_usual(&plan)+1,plan.blocked,plan.forced};
            for (size_t i=0;i<9;i++) encode(out+1+i*8,8,fields[i]);
            size=73;
        }
    } else if (in[1]==19 && n==130 && owner && number(in+74)>=0 && number(in+82)>=0 &&
               number(in+90)>=0 && number(in+98)>=0 && number(in+98)<=21991231 &&
               number(in+106)>=0 && number(in+106)<=10000 &&
               number(in+114)>=0 && number(in+114)<=1 && number(in+122)>=0 && number(in+122)<=1) {
        Plan plan={.fee=number(in+90),.end=(int)number(in+98),.grace=(int)number(in+106)-1,
                   .blocked=number(in+114),.forced=number(in+122)};
        rc=plan_prepare(&w->customer,&s->admin,&t,s->billing,now,today,owner,
                        number(in+74),number(in+82),plan);
        if (!rc) {
            encode(out+1,8,owner);
            memcpy(out+9,w->customer.token,16);
            size=25;
        }
    } else if (in[1]==16 && n==74) {
        Profile p={0};
        rc=admin_authorized(&s->admin,&t,now) ? OK : FORBIDDEN;
        if (!rc && owner) rc=registry_profile(s->billing,owner,&p);
        if (!rc) {
            encode(out+1,8,p.id);
            encode(out+9,8,p.version);
            encode(out+17,4,p.cap==INT_MAX ? 0 : p.cap);
            encode(out+21,4,today);
            memcpy(out+25,p.name,sizeof p.name);
            memcpy(out+154,p.phone,sizeof p.phone);
            size=187;
        }
    } else if (in[1]==14 && n>=100 && number(in+74)>=0 && in[98] && in[98]<=128 &&
               n>=99u+in[98] && n-99u-in[98]<=24 && !memchr(in+99,0,n-99) &&
               decode32(in+82)<=999 && decode32(in+86)<=999999 &&
               decode32(in+90)<=21991231 && decode32(in+94)<=10000) {
        Profile p={.id=owner,.version=number(in+74),.cap=(int)decode32(in+82)};
        memcpy(p.name,in+99,in[98]);
        memcpy(p.phone,in+99+in[98],n-99-in[98]);
        rc=customer_prepare(&w->customer,&s->admin,&t,s->billing,now,today,&p,
            (int)decode32(in+86),(int)decode32(in+90),(int)decode32(in+94)-1);
        if (!rc) {
            encode(out+1,8,w->customer.profile.id);
            memcpy(out+9,w->customer.token,16);
            size=25;
        }
    } else if (in[1]==17 && (n==103 || n==115) && (in[90]==12 || (n==103 && !in[90] && !number(in+82))) && !memchr(in+91,0,n-91)) {
        char old[13]={0},next[13]={0};
        memcpy(old,in+91,in[90]);
        memcpy(next,in+91+in[90],n-91-in[90]);
        rc=device_prepare(&w->customer,&s->admin,&t,s->billing,now,today,owner,
                          number(in+74),number(in+82),old,next);
        if (!rc) {
            encode(out+1,8,owner);
            memcpy(out+9,w->customer.token,16);
            size=25;
        }
    } else if (in[1]==15 && n==90 && owner) {
        rc=customer_confirm(&w->customer,&s->admin,&t,s->billing,now,today,owner,in+74);
        if (!rc) {
            encode(out+1,8,owner);
            size=9;
        }
        if (rc==DB_ERROR) w->disabled=true;
    }
    OPENSSL_cleanse(&t,sizeof t);
    out[0]=!rc ? 0 : rc==MISSING ? 1 : rc==FORBIDDEN ? 2 :
           rc==DB_ERROR || rc==AUTH_ERROR ? 5 : 4;
    return size;
}

static void close_recovery(Writer *w)
{
    ledger_review_close(w->recovery);
    w->recovery=NULL;
    OPENSSL_cleanse(w->handle,sizeof w->handle);
    memset(w->extra,0,sizeof w->extra);
    w->opened=0;
}

static size_t impact_reply(Writer *w,const LedgerImpact *v,unsigned char *out,int64_t now)
{
    w->extra[0]=v->settings;
    w->extra[1]=v->ack;
    w->opened=now;
    out[0]=0;
    memcpy(out+1,w->handle,16);
    const ImpactRows rows[]={v->customers,v->devices,v->ledger,v->receipts,v->notes,v->rates,v->audit};
    for (size_t i=0;i<7;i++) {
        encode(out+17+i*24,8,rows[i].added);
        encode(out+25+i*24,8,rows[i].removed);
        encode(out+33+i*24,8,rows[i].changed);
    }
    encode(out+185,8,v->current_taka);
    encode(out+193,8,v->candidate_taka);
    return 201;
}

/* Shared by both writers. Returns the reply size, or 0 for other requests. */
static size_t review_reply(Writer *w,const unsigned char *in,unsigned char *out)
{
    if (in[1]!=28 && in[1]!=29) return 0;
    if (!w->recovery || CRYPTO_memcmp(in+66,w->handle,16)) return 1;
    if (in[1]==29) {
        close_recovery(w);
        out[0]=0;
        out[1]=1;
        return 2;
    }
    if (ledger_review_check(w->recovery)) {
        close_recovery(w);
        return 1;
    }
    for (size_t i=0;i<2;i++) {
        encode(out+1+i*24,8,w->extra[i].added);
        encode(out+9+i*24,8,w->extra[i].removed);
        encode(out+17+i*24,8,w->extra[i].changed);
    }
    out[0]=0;
    return 49;
}

static bool open_ledger(Writer *w)
{
    sqlite3 **db=&w->service.billing;
    return !lstat(FILE_NAME,&w->file) && verified(w) &&
        !store_open(FILE_NAME,false,db) && verified(w) && !collection_index(*db) &&
        !rates_init(*db) &&
#ifdef BILLING_WRITER
        /* Always present, so backups match whether or not the portal is used. */
        !portal_init(*db);
#else
        !portal_settings_init(*db);
#endif
}

#ifdef BILLING_WRITER
#ifndef TRANSFER_IDLE
#define TRANSFER_IDLE 60
#endif
/* 86 reviews "Pay next month": customer, revision (8 each), last day with
 * internet (4), 0 for the usual grace days. Reply: status, approval (16) for 15,
 * then as it would be: end, last day (4 each), unpaid months (1), due (8), and
 * once the next month begins its day (4) and the amount then (8), both 0 if the
 * internet ends before.
 * 87 lists the customers who pay next month, after a customer (8): status, rows,
 * 1 if there are more, day (4), then rows of customer, revision, fee, due (8
 * each), end, last day (4 each), unpaid months, day of renewal, 1 if the
 * internet is on, length of the name (1 each), name. The rest is zero. */
enum { FIRMWARE=105, JOURNAL=102, STATEMENT=103, LAST_BATCH=101, PLAN_BATCH=100, DUES=99, TARIFF=98, POSTPONE=86, POSTPONED=87, POSTPONE_REPLY=47, POSTPONED_REPLY=1611, POSTPONED_ROW=44,
       DUES_ROW=212, DUES_PAGE=18, DUES_REPLY=3855 };
_Static_assert(15+DUES_ROW*DUES_PAGE<=(int)DUES_REPLY && (int)DUES_REPLY<=(int)OUTPUT && (int)BOOK_REPLY<=(int)OUTPUT,"a collection page fits");
enum { STATUS_CLOCK=6, STATUS_STORAGE=7, ROOM=256*1024 };
_Static_assert((int)NEARBY_REPLY<=(int)OUTPUT && (int)SEEN_REPLY<=(int)OUTPUT && (int)NAMES_REPLY<=(int)OUTPUT,"device pages fit");

static void close_transfer(Writer *w)
{
    archive_close(&w->archive);
    OPENSSL_cleanse(w->transfer,sizeof w->transfer);
    w->moved=0;
}

static void expire_transfer(Writer *w,int64_t now)
{
    if (w->archive.open && (now<w->moved || now-w->moved>=TRANSFER_IDLE ||
        now>=w->service.admin.expires)) close_transfer(w);
}

/* Remove an abandoned upload even if no other request ever arrives. */
#ifndef IDLE_EVERY
#define IDLE_EVERY 30
#endif
static bool clock_now(Writer *w,int today,int *latest,enum ClockState *state);
static bool narrow(void);
static void idle(void *context)
{
    Writer *w=context;
    struct timespec now;
    if (w->archive.open && !clock_gettime(CLOCK_MONOTONIC,&now)) expire_transfer(w,now.tv_sec);
    if (clock_gettime(CLOCK_BOOTTIME,&now)) return;
    seen_poll(&w->seen,w->links.role[1].name,now.tv_sec);
    if (now.tv_sec-w->conflicts.polled<IDLE_EVERY) return;
    w->conflicts.polled=now.tv_sec;
    struct timespec wall;
    int latest;
    enum ClockState state;
    if (w->disabled || !w->service.billing || clock_gettime(CLOCK_REALTIME,&wall) ||
        !clock_now(w,report_day(wall.tv_sec),&latest,&state) || state!=CLOCK_READY || narrow()) return;
    ForeignState others;
    foreign_read(w->runtime,&others);
    if (others.count) conflicts_note(&w->conflicts,&others,now.tv_sec,wall.tv_sec);
    /* Once a day a copy of the records in a place of its own. Never while
     * somebody reviews, restores or sends one. Looks again in an hour. */
    if (w->recovery || w->archive.open || (w->saved && now.tv_sec-w->saved<3600)) return;
    BackupInfo list[BACKUP_COUNT];
    backups_list(list);
    w->saved=now.tv_sec;
    if (list[BACKUP_DAILY-1].saved && report_day(list[BACKUP_DAILY-1].saved)==report_day(wall.tv_sec)) return;
    if (verified(w)) (void)backup_daily(w->service.billing,FILE_NAME);
}

/* Once this process has seen a disciplined clock, a later outage does not
 * stop the owner. A date before the newest record always does. */
static bool clock_now(Writer *w,int today,int *latest,enum ClockState *state)
{
    w->clock_seen|=clock_disciplined();
    *latest=clock_latest(w->service.billing);
    *state=clock_state(w->clock_seen,today,*latest);
    return *latest>=0;
}

/* Every operation that prepares or commits a record. A quote (8) saves
 * nothing, but its dates would be wrong too. */
static bool dated(unsigned char op)
{
    return op==8 || op==PREPARE || op==CONFIRM || op==14 || op==15 || op==17 || op==19 ||
        op==21 || op==23 || op==24 || (op>=49 && op<=52) || op==60 || op==61
#ifdef BILLING_WRITER
        || op==JOURNAL || op==TEXT_SAVE || op==PLAN_BATCH || op==DUES || op==TARIFF || op==TOLD_REFUSE || op==POSTPONE || op==POSTPONED
#endif
        ;
}

/* The records need room for their journal. A transaction that runs out of it
 * ends this process, so say so before it starts. Deletions check for
 * themselves: they are the way out. */
static bool narrow(void)
{
    struct statvfs fs;
    return !statvfs(".",&fs) && (uint64_t)fs.f_bavail*fs.f_frsize<ROOM;
}

static bool crowded(unsigned char op) { return dated(op) && op!=8 && op<49 && narrow(); }

/* 36 export one slot, 37 read a sealed part, 38 start an import, 39 write a
 * sealed part, 40 cancel, 41 clock. An import can only fill its own slot. It
 * reaches the live records through the same review and restore as a backup. */
static size_t transfer(Writer *w,const unsigned char *in,size_t n,unsigned char *out,
                       int64_t now,int today)
{
    out[0]=4;
    if (n<66) return 1;
    Ticket t;
    memcpy(&t,in+2,sizeof t);
    bool allowed=admin_authorized(&w->service.admin,&t,now);
    OPENSSL_cleanse(&t,sizeof t);
    if (!allowed) { out[0]=2; return 1; }
    const unsigned char *data=in+66;
    n-=66;
    if (in[1]==41) {
        int latest;
        enum ClockState state;
        if (n) return 1;
        if (!clock_now(w,today,&latest,&state)) { out[0]=5; return 1; }
        out[0]=0;
        out[1]=(unsigned char)state;
        encode(out+2,4,(uint64_t)today);
        encode(out+6,4,(uint64_t)latest);
        return 10;
    }
    if (in[1]==36 || in[1]==38) {
        int rc;
        /* The interface runs one step at a time. A new start replaces an
         * earlier transfer that a lost connection left open. */
        close_transfer(w);
        if (in[1]==36) {
            if (n<2) return 1;
            rc=archive_export(&w->archive,data[0],data+1,n-1);
        } else {
            if (n<ARCHIVE_HEADER+2 || data[ARCHIVE_HEADER]>1) return 1;
            rc=archive_import(&w->archive,data,data[ARCHIVE_HEADER]==1,
                data+ARCHIVE_HEADER+1,n-ARCHIVE_HEADER-1);
        }
        if (!rc && RAND_bytes(w->transfer,16)!=1) rc=DB_ERROR;
        if (rc) {
            close_transfer(w);
            out[0]=rc==MISSING ? 1 : rc==DB_ERROR ? STATUS_STORAGE : 4;
            return 1;
        }
        w->moved=now;
        out[0]=0;
        memcpy(out+1,w->transfer,16);
        if (in[1]==38) return 17;
        memcpy(out+17,w->archive.header,ARCHIVE_HEADER);
        return 17+ARCHIVE_HEADER;
    }
    if (n<16 || !w->archive.open || CRYPTO_memcmp(data,w->transfer,16)) return 1;
    if (in[1]==40) {
        if (n!=16) return 1;
        close_transfer(w);
        out[0]=0;
        out[1]=1;
        return 2;
    }
    if (in[1]==37 ? n!=20 : n<=20) return 1;
    w->moved=now;
    size_t size=1;
    if (in[1]==37) {
        size=archive_read(&w->archive,decode32(data+16),out+1)+1;
        if (size>1) out[0]=0;
    } else {
        enum ArchiveResult result;
        int rc=archive_write(&w->archive,decode32(data+16),data+20,n-20,w->service.billing,&result);
        /* A review of the replaced copy must not survive its removal. */
        if (result==ARCHIVE_SAVED) close_recovery(w);
        out[0]=!rc ? 0 : rc==DB_ERROR ? STATUS_STORAGE : 4;
        if (!rc) {
            out[1]=(unsigned char)result;
            size=2;
        }
    }
    if (!w->archive.open) close_transfer(w);
    return size;
}

/* The collector owns usage.db. Read it only, and follow a file that appears
 * or is replaced while the writer runs. Billing never depends on it. */
static bool open_usage(Writer *w)
{
    ReportService *s=&w->service;
    if (s->ledger && same_file(USAGE_NAME,&w->usage)) return true;
    OPENSSL_cleanse(&s->walk,sizeof s->walk);
    OPENSSL_cleanse(&w->bot.report,sizeof w->bot.report);
    if (s->ledger) sqlite3_close(s->ledger);
    s->ledger=NULL;
    if (lstat(USAGE_NAME,&w->usage) || !same_file(USAGE_NAME,&w->usage)) return false;
    if (!sqlite3_open_v2(USAGE_NAME,&s->ledger,SQLITE_OPEN_READONLY|SQLITE_OPEN_NOFOLLOW,NULL) &&
        !sqlite3_busy_timeout(s->ledger,1000) &&
        !sqlite3_exec(s->ledger,"PRAGMA trusted_schema=OFF; PRAGMA query_only=ON",NULL,NULL,NULL) &&
        usage_current(s->ledger) && same_file(USAGE_NAME,&w->usage)) return true;
    if (s->ledger) sqlite3_close(s->ledger);
    s->ledger=NULL;
    return false;
}

/* 5 and 6 are the reports. 45 tells whether collection works and why not. */
static size_t usage(Writer *w,unsigned char *in,size_t n,unsigned char *out,
                    const struct timespec *now,const struct timespec *wall)
{
    bool ready=open_usage(w);
    if (in[1]!=45) {
        size_t size=report_request(&w->service,in,n,out,now->tv_sec,wall->tv_sec);
        /* Busy, missing or changed during the walk. The panel ends a session
         * on "unavailable", so ask it to read again instead. */
        if (out[0]==5) out[0]=4;
        return size;
    }
    out[0]=4;
    if (n!=67 || in[66]!=1) return 1;
    Ticket t;
    memcpy(&t,in+2,sizeof t);
    bool allowed=admin_authorized(&w->service.admin,&t,now->tv_sec);
    OPENSSL_cleanse(&t,sizeof t);
    if (!allowed) { out[0]=2; return 1; }
    TrafficState state;
    traffic_state_read(w->runtime,&state);
    out[0]=0;
    out[1]=(unsigned char)state.mode;
    out[2]=ready;
    encode(out+3,4,state.recording);
    encode(out+7,4,state.mismatched);
    encode(out+11,4,state.excess);
    encode(out+15,8,(uint64_t)state.stamp);
    return 23;
}

/* 46 tells whether internet access is really enforced, and why not. */
/* Other routers that interfere on the customer network. The request holds one
 * byte, 1. Reply: status, enum ForeignMode, number of rows, then FOREIGN_MAX
 * rows of kind, connection, MAC, IPv4 address, seconds since then (4) and port.
 * Unused rows are zero. */
static size_t foreign(Writer *w,const unsigned char *in,size_t n,unsigned char *out,int64_t now)
{
    enum { ROW=1+1+6+4+4+FOREIGN_PORT, REPLY=3+FOREIGN_MAX*ROW };
    out[0]=4;
    if (n!=67 || in[66]!=1) return 1;
    Ticket t;
    memcpy(&t,in+2,sizeof t);
    bool allowed=admin_authorized(&w->service.admin,&t,now);
    OPENSSL_cleanse(&t,sizeof t);
    if (!allowed) { out[0]=2; return 1; }
    ForeignState state;
    struct timespec boot;
    foreign_read(w->runtime,&state);
    if (clock_gettime(CLOCK_BOOTTIME,&boot)) return 1;
    memset(out,0,REPLY);
    out[1]=(unsigned char)state.mode;
    out[2]=(unsigned char)state.count;
    for (size_t i=0;i<state.count;i++) {
        const ForeignRow *r=&state.rows[i];
        unsigned char *p=out+3+ROW*i;
        p[0]=r->kind;
        p[1]=r->via;
        memcpy(p+2,r->mac,6);
        memcpy(p+8,r->address,4);
        encode(p+12,4,boot.tv_sec>r->last ? (uint64_t)(boot.tv_sec-r->last) : 0);
        memcpy(p+16,r->port,FOREIGN_PORT);
    }
    return REPLY;
}

/* 78 reads the guest codes after a customer id: status, number of rows, 1 if
 * there are more, then CODE_ROWS rows of id and code. 79 saves one code for a
 * customer, empty to remove it: status, then 1 saved, 2 another customer has
 * it, 3 this customer is not free or gone. Unused bytes are zero. */
enum { CODE_READ=78, CODE_SAVE=79, CODE_ROWS=100, CODE_REPLY=3+CODE_ROWS*(8+GUEST_MOST) };
_Static_assert((int)CODE_REPLY<=(int)OUTPUT,"a page of guest codes fits");
static size_t guest_codes(Writer *w,const unsigned char *in,size_t n,unsigned char *out,int64_t now)
{
    sqlite3 *db=w->service.billing;
    out[0]=4;
    if (n!=(in[1]==CODE_SAVE ? 74u+GUEST_MOST : 74u) || number(in+66)<0) return 1;
    Ticket t;
    memcpy(&t,in+2,sizeof t);
    bool allowed=admin_authorized(&w->service.admin,&t,now);
    OPENSSL_cleanse(&t,sizeof t);
    if (!allowed) { out[0]=2; return 1; }
    if (in[1]==CODE_READ) {
        GuestCode rows[CODE_ROWS+1];
        int count=guest_list(db,number(in+66),rows,CODE_ROWS+1);
        if (count<0) { out[0]=5; return 1; }
        memset(out,0,CODE_REPLY);
        out[2]=count>CODE_ROWS;
        if (count>CODE_ROWS) count=CODE_ROWS;
        out[1]=(unsigned char)count;
        for (int i=0;i<count;i++) {
            unsigned char *p=out+3+i*(8+GUEST_MOST);
            encode(p,8,(uint64_t)rows[i].owner);
            memcpy(p+8,rows[i].code,strlen(rows[i].code));
        }
        return CODE_REPLY;
    }
    char text[GUEST_MOST+1]={0};
    memcpy(text,in+74,GUEST_MOST);
    sqlite3_int64 code=guest_number(text);
    if (*text && !code) return 1;
    if (narrow()) { out[0]=STATUS_STORAGE; return 1; }
    int rc=guest_save(db,number(in+66),code);
    if (rc==DB_ERROR) { out[0]=STATUS_STORAGE; return 1; }
    out[0]=0;
    out[1]=!rc ? 1 : rc==EXISTS ? 2 : 3;
    return 2;
}

/* The ticket and clock are checked just as for a plan change. A revision
 * covers both the customer and the inherited default. 255 reads only. */
static size_t tariff_request(Writer *w,const unsigned char *in,size_t n,unsigned char *out,int64_t now,int today)
{
    out[0]=4;
    if ((n!=83 && n!=85) || number(in+66)<0 || number(in+74)<0) return 1;
    Ticket t;
    memcpy(&t,in+2,sizeof t);
    bool allowed=admin_authorized(&w->service.admin,&t,now);
    OPENSSL_cleanse(&t,sizeof t);
    if (!allowed) { out[0]=2; return 1; }
    int64_t owner=number(in+66);
    sqlite3 *db=w->service.billing;
    if (in[82]!=255) {
        if (narrow()) { out[0]=STATUS_STORAGE; return 1; }
        int rc=store_schedule(db,owner,number(in+74),today,in[82],n==85 ? in[83] : 0,n==85 ? in[84] : 0);
        if (rc) { out[0]=rc==DB_ERROR ? 5 : 4; return 1; }
    }
    Tariff rule;
    if (store_tariff(db,owner,&rule)) { out[0]=5; return 1; }
    out[0]=0;
    encode(out+1,8,rule.seq);
    out[9]=(unsigned char)rule.mode;
    out[10]=(unsigned char)rule.global;
    out[11]=(unsigned char)rule.bill_day;
    out[12]=(unsigned char)rule.grace_day;
    out[13]=(unsigned char)rule.default_bill;
    out[14]=(unsigned char)rule.default_grace;
    return 15;
}

/* A bounded page, consistent with the customer portal. No receipt or
 * customer mutation can interleave during the SELECT. */
static size_t dues_request(Writer *w,const unsigned char *in,size_t n,unsigned char *out,int64_t now,int today)
{
    out[0]=4;
    if (n!=74 || number(in+66)<0) return 1;
    Ticket t;
    memcpy(&t,in+2,sizeof t);
    bool allowed=admin_authorized(&w->service.admin,&t,now);
    OPENSSL_cleanse(&t,sizeof t);
    if (!allowed) { out[0]=2; return 1; }
    sqlite3 *db=w->service.billing;
    sqlite3_stmt *q=NULL;
    const char *sql="SELECT id,name FROM customer WHERE retired=0 AND id>?1 ORDER BY id LIMIT 19";
    memset(out,0,DUES_REPLY);
    out[0]=5;
    encode(out+3,4,today);
    encode(out+7,8,sqlite3_total_changes64(db));
    /* The newest payment that was not taken back, and all of this month. */
    static const char paid[]="SELECT " PAID_DAY " AS paid,p.amount,(SELECT coalesce(sum(p.amount),0) FROM ledger p WHERE p.id=?1 AND p.op IN (1,2) "
        "AND " PAID_DAY " BETWEEN ?2 AND ?3 AND NOT EXISTS(SELECT 1 FROM ledger n WHERE n.id=p.id AND n.rev=p.rev+1 AND n.op IN (2,3))) "
        "FROM ledger p WHERE p.id=?1 AND p.op IN (1,2) AND NOT EXISTS(SELECT 1 FROM ledger n WHERE n.id=p.id AND n.rev=p.rev+1 AND n.op IN (2,3)) "
        "ORDER BY paid DESC,p.rev DESC LIMIT 1";
    sqlite3_stmt *last_paid=NULL;
    if (sqlite3_prepare_v2(db,sql,-1,&q,NULL)) return 1;
    if (sqlite3_prepare_v2(db,paid,-1,&last_paid,NULL)) { sqlite3_finalize(q); return 1; }
    int step=sqlite3_bind_int64(q,1,number(in+66)) || sqlite3_bind_int(last_paid,2,today/100*100+1) ||
        sqlite3_bind_int(last_paid,3,today) ? SQLITE_ERROR : SQLITE_ROW;
    while (step==SQLITE_ROW && (step=sqlite3_step(q))==SQLITE_ROW) {
        if (out[1]==DUES_PAGE) { out[2]=1; step=SQLITE_DONE; break; }
        Entry e;
        const unsigned char *name=sqlite3_column_text(q,1);
        int size=sqlite3_column_bytes(q,1);
        if (!name || size>128 || store_latest(db,sqlite3_column_int64(q,0),&e)) break;
        billing_settled(&e.account,today);
        const Account *a=&e.account;
        const Plan *p=&a->plan;
        enum State state=billing_state(p,today);
        int64_t due=0,extra=0;
        int last=billing_grace_end(p);
        if (state==INVALID || last<0 || a->last_day>today) break;
        if (p->fee && (state==EXPIRED || state==GRACE) &&
            (billing_total(a,today,1,&due) || billing_charge(a,today,&extra))) break;
        unsigned char *r=out+15+DUES_ROW*out[1];
        encode(r,8,a->id);
        encode(r+8,8,a->revision);
        encode(r+16,8,p->fee);
        encode(r+24,8,p->credit);
        encode(r+32,8,due);
        encode(r+40,8,extra);
        encode(r+48,4,p->end);
        encode(r+52,4,last);
        r[56]=(unsigned char)state;
        r[57]=billing_promised(p);
        r[58]=a->monthly_only;
        r[59]=(unsigned char)size;
        r[188]=due ? (unsigned char)billing_periods(a,today) : 0;
        memcpy(r+60,name,(size_t)size);
        sqlite3_reset(last_paid);
        int found=sqlite3_bind_int64(last_paid,1,(int64_t)a->id) ? SQLITE_ERROR : sqlite3_step(last_paid);
        if (found==SQLITE_ROW) {
            encode(r+192,4,sqlite3_column_int(last_paid,0));
            encode(r+196,8,sqlite3_column_int64(last_paid,1));
            encode(r+204,8,sqlite3_column_int64(last_paid,2));
        } else if (found!=SQLITE_DONE) break;
        out[1]++;
    }
    sqlite3_finalize(last_paid);
    if (sqlite3_finalize(q) || step!=SQLITE_DONE) return 1;
    out[0]=0;
    return DUES_REPLY;
}

/* Each accepted row replaces the previous review token. An interrupted
 * preview cannot be confirmed with a token for a different set of rows. */
static size_t batch_request(Writer *w,const unsigned char *in,size_t n,unsigned char *out,int64_t now,int today)
{
    out[0]=4;
    if (n!=83 && n!=131) return 1;
    Ticket t;
    memcpy(&t,in+2,sizeof t);
    if (!admin_authorized(&w->service.admin,&t,now)) { out[0]=2; return 1; }
    sqlite3 *db=w->service.billing;
    int i=in[66];
    if (i==0 && n==131) {
        OPENSSL_cleanse(&w->batch,sizeof w->batch);
        w->batch.ticket=t;
        w->batch.day=today;
        w->batch.deadline=now+120;
    } else if (!w->batch.count || now>=w->batch.deadline || today!=w->batch.day ||
               CRYPTO_memcmp(&w->batch.ticket,&t,sizeof t) || CRYPTO_memcmp(w->batch.token,in+67,16)) return 1;
    if (n==83) {
        if (i!=w->batch.count) return 1;
        if (narrow()) { out[0]=STATUS_STORAGE; return 1; }
        int rc=store_batch(db,w->batch.rows,i,today);
        OPENSSL_cleanse(&w->batch,sizeof w->batch);
        if (rc) return 1;
        memset(out,0,17);
        return 17;
    }
    if (i!=w->batch.count || i>=PLAN_BATCH_MAX || number(in+83)<=0 ||
        number(in+91)<0 || number(in+99)<0 || decode32(in+107)>999999 ||
        decode32(in+111)>21991231 || decode32(in+115)>10000 || in[119]>1 || in[120]>1) return 1;
    Plan next={.fee=decode32(in+107),.end=(int)decode32(in+111),.grace=(int)decode32(in+115)-1,
               .blocked=in[119],.forced=in[120]};
    int64_t owner=number(in+83);
    for (int j=0;j<i;j++) if (w->batch.rows[j].id==(uint64_t)owner) return 1;
    Entry latest;
    if (store_latest(db,owner,&latest) || billing_promised(&latest.account.plan)) return 1;
    Tariff tariff;
    int rule=(in[129]<<8)|in[130];
    if (store_tariff(db,owner,&tariff) || number(in+121)!=tariff.seq || rule>4095 ||
        (rule&3)==3 || ((rule&3)!=2 && rule>2)) return 1;
    int old=tariff.mode | (tariff.bill_day<<2) | (tariff.grace_day<<7);
    CustomerReview review={0};
    int rc=plan_prepare(&review,&w->service.admin,&t,db,now,today,owner,number(in+91),number(in+99),next);
    if (rc==BAD_INPUT && rule!=old) {
        Plan p=latest.account.plan;
        Profile profile;
        if (p.end!=next.end || p.grace!=next.grace || p.fee!=next.fee || p.blocked!=next.blocked ||
            p.forced!=next.forced || registry_profile(db,owner,&profile) ||
            profile.version!=number(in+91) || latest.account.revision!=(uint64_t)number(in+99) ||
            RAND_bytes(review.token,16)!=1) return 1;
        review.profile=profile;
        review.revision=latest.account.revision;
        review.plan=p;
    } else if (rc) return 1;
    w->batch.rows[i]=(PlanEdit){owner,review.profile.version,review.revision,review.plan,tariff.seq,rule};
    w->batch.count++;
    memcpy(w->batch.token,review.token,16);
    customer_clear(&review);
    out[0]=0;
    memcpy(out+1,w->batch.token,16);
    return 17;
}

/* How the copies for the owner's Google Drive are doing. drive/ makes them. */
static size_t copies(Writer *w,const unsigned char *in,size_t n,unsigned char *out,int64_t now)
{
    out[0]=4;
    if (n!=67 || in[66]!=1) return 1;
    Ticket t;
    memcpy(&t,in+2,sizeof t);
    /* The Overview asks by itself. That keeps no session alive. */
    bool allowed=admin_valid(&w->service.admin,&t,now);
    OPENSSL_cleanse(&t,sizeof t);
    if (!allowed) { out[0]=2; return 1; }
    DriveState s;
    (void)drive_state_read(&s);
    out[0]=0;
    out[1]=s.on==1;
    out[2]=s.busy==1;
    out[3]=s.trouble!=0;
    const int64_t all[]={s.tried,s.last,s.size};
    for (int i=0;i<3;i++) for (int k=0;k<8;k++) out[4+8*i+k]=(unsigned char)((uint64_t)all[i]>>(56-8*k));
    return DRIVE_REPLY;
}

/* Only propose the inverse if the entire last batch is untouched. Never
 * replace a subsequent receipt, a retired customer or a distinct anchor. */
static size_t last_batch(Writer *w,const unsigned char *in,size_t n,unsigned char *out,int64_t now)
{
    out[0]=4;
    if (n!=67 || in[66]!=1) return 1;
    Ticket t;
    memcpy(&t,in+2,sizeof t);
    if (!admin_authorized(&w->service.admin,&t,now)) { out[0]=2; return 1; }
    sqlite3 *db=w->service.billing;
    sqlite3_stmt *q=NULL;
    Tariff tariff;
    if (store_tariff(db,0,&tariff)) return 1;
    const char *sql="SELECT owner,rev,old_rule,(SELECT max(seq) FROM plan_batch) FROM plan_batch WHERE batch=(SELECT max(batch) FROM plan_batch) ORDER BY owner";
    if (sqlite3_prepare_v2(db,sql,-1,&q,NULL)) return 1;
    memset(out,0,POSTPONED_REPLY);
    out[0]=4;
    encode(out+2,8,tariff.seq);
    int step;
    while ((step=sqlite3_step(q))==SQLITE_ROW) {
        if (sqlite3_column_int64(q,3)!=tariff.seq) break;
        int64_t owner=sqlite3_column_int64(q,0),rev=sqlite3_column_int64(q,1);
        Entry current,old;
        Profile profile;
        if (out[1]>=PLAN_BATCH_MAX || rev<=0 || registry_profile(db,owner,&profile) ||
            store_latest(db,owner,&current) || current.account.revision!=(uint64_t)rev ||
            current.op!=POLICY || store_before(db,owner,rev,&old)) break;
        Plan p=old.account.plan;
        if (billing_promised(&p) || p.fee>999999 || p.grace>9999 ||
            (p.end!=current.account.plan.end && p.anchor!=p.end%100)) break;
        unsigned char *r=out+10+32*out[1];
        encode(r+30,2,sqlite3_column_int(q,2));
        encode(r,8,owner);
        encode(r+8,8,rev);
        encode(r+16,4,p.fee);
        encode(r+20,4,p.end);
        encode(r+24,4,p.grace+1);
        r[28]=p.blocked;
        r[29]=p.forced;
        out[1]++;
    }
    if (sqlite3_finalize(q) || step!=SQLITE_DONE || !out[1]) return 1;
    out[0]=0;
    return POSTPONED_REPLY;
}

/* Aggregate only actual receipts. Exclude replaced and reversed payments.
 * Discounts change service, never the cash total. Rows are paged by seq. */
static int statement(sqlite3 *db,const unsigned char *in,unsigned char *out)
{
    int first=(int)decode32(in),last=(int)decode32(in+4);
    int64_t owner=number(in+8),after=number(in+16);
    if (first<20000101 || last<first || last>21991231 || owner<0 || after<0) return BAD_INPUT;
    sqlite3_stmt *q=NULL;
    int accounts=0;
    int64_t fees=0;
    if (!owner && extra_expected(db,last,&fees,&accounts)) return DB_ERROR;
    encode(out+507,8,(uint64_t)fees);
    encode(out+515,4,(uint64_t)accounts);
    const char *cash="SELECT coalesce(" EDITED("method") ",m.method,0) AS way,sum(p.amount),count(*) FROM ledger p "
        "LEFT JOIN payment_note m ON m.id=p.id AND m.rev=p.rev "
        "WHERE " PAID_DAY " BETWEEN ?1 AND ?2 AND p.op IN (1,2) AND (?3=0 OR p.id=?3) "
        "AND NOT EXISTS(SELECT 1 FROM ledger n WHERE n.id=p.id AND n.rev=p.rev+1 AND n.op IN (2,3)) "
        "GROUP BY way";
    if (sqlite3_prepare_v2(db,cash,-1,&q,NULL)) return DB_ERROR;
    int step=sqlite3_bind_int(q,1,first) || sqlite3_bind_int(q,2,last) || sqlite3_bind_int64(q,3,owner) ? SQLITE_ERROR : SQLITE_ROW;
    while (step==SQLITE_ROW && (step=sqlite3_step(q))==SQLITE_ROW) {
        int method=sqlite3_column_int(q,0);
        if (method<0 || method>5) break;
        encode(out+1+method*12,8,sqlite3_column_int64(q,1));
        encode(out+9+method*12,4,sqlite3_column_int64(q,2));
    }
    if (sqlite3_finalize(q) || step!=SQLITE_DONE) return DB_ERROR;
    if (sqlite3_table_column_metadata(db,"main","journal",NULL,NULL,NULL,NULL,NULL,NULL)!=SQLITE_OK) return OK;
    const char *sum="SELECT kind,sum(amount) FROM journal WHERE day BETWEEN ?1 AND ?2 AND (?3=0 OR owner=?3) GROUP BY kind";
    if (sqlite3_prepare_v2(db,sum,-1,&q,NULL)) return DB_ERROR;
    step=sqlite3_bind_int(q,1,first) || sqlite3_bind_int(q,2,last) || sqlite3_bind_int64(q,3,owner) ? SQLITE_ERROR : SQLITE_ROW;
    while (step==SQLITE_ROW && (step=sqlite3_step(q))==SQLITE_ROW) {
        int kind=sqlite3_column_int(q,0);
        if (kind<1 || kind>6) break;
        encode(out+73+8*(kind-1),8,sqlite3_column_int64(q,1));
    }
    if (sqlite3_finalize(q) || step!=SQLITE_DONE) return DB_ERROR;
    const char *items="SELECT seq,owner,rev,day,kind,amount,memo FROM journal WHERE day BETWEEN ?1 AND ?2 "
        "AND (?3=0 OR owner=?3) AND (?4=0 OR seq<?4) ORDER BY seq DESC LIMIT 4";
    if (sqlite3_prepare_v2(db,items,-1,&q,NULL)) return DB_ERROR;
    step=sqlite3_bind_int(q,1,first) || sqlite3_bind_int(q,2,last) || sqlite3_bind_int64(q,3,owner) ||
        sqlite3_bind_int64(q,4,after) ? SQLITE_ERROR : SQLITE_ROW;
    while (step==SQLITE_ROW && (step=sqlite3_step(q))==SQLITE_ROW) {
        if (out[121]==3) { out[122]=1; step=SQLITE_DONE; break; }
        unsigned char *r=out+123+128*out[121];
        for (int k=0;k<3;k++) encode(r+k*8,8,sqlite3_column_int64(q,k));
        encode(r+24,4,sqlite3_column_int64(q,3));
        r[28]=(unsigned char)sqlite3_column_int(q,4);
        encode(r+29,8,sqlite3_column_int64(q,5));
        const unsigned char *memo=sqlite3_column_text(q,6);
        int len=sqlite3_column_bytes(q,6);
        if (!memo || len<1 || len>88) break;
        r[37]=(unsigned char)len;
        memcpy(r+38,memo,(size_t)len);
        out[121]++;
    }
    return sqlite3_finalize(q) || step!=SQLITE_DONE ? DB_ERROR : OK;
}

static size_t journal_request(Writer *w,const unsigned char *in,size_t n,unsigned char *out,int64_t now,int today)
{
    memset(out,0,POSTPONED_REPLY);
    out[0]=4;
    if (n<66) return 1;
    Ticket t;
    memcpy(&t,in+2,sizeof t);
    if (!admin_authorized(&w->service.admin,&t,now)) { out[0]=2; return 1; }
    sqlite3 *db=w->service.billing;
    Journal *j=&w->adjustment.row;
    if (in[1]==STATEMENT) {
        if (n!=90 || statement(db,in+66,out)) return 1;
    } else if (n==82) {
        if (!w->adjustment.deadline || now>=w->adjustment.deadline || today!=j->day ||
            CRYPTO_memcmp(&w->adjustment.ticket,&t,sizeof t) || CRYPTO_memcmp(w->adjustment.token,in+66,16)) return 1;
        if (narrow()) { out[0]=STATUS_STORAGE; return 1; }
        int rc=store_journal(db,j,true);
        OPENSSL_cleanse(&w->adjustment,sizeof w->adjustment);
        if (rc) return 1;
    } else {
        OPENSSL_cleanse(&w->adjustment,sizeof w->adjustment);
        if (n<100 || n>187 || number(in+66)<0 || number(in+74)<0 || number(in+82)<0 ||
            number(in+90)<=0 || memchr(in+99,0,n-99)) return 1;
        j->id=number(in+66); j->version=number(in+74); j->rev=number(in+82);
        j->amount=number(in+90); j->kind=in[98]; j->day=today;
        memcpy(j->memo,in+99,n-99);
        if (!panel_text(j->memo,sizeof j->memo,64) || store_journal(db,j,false) ||
            RAND_bytes(w->adjustment.token,16)!=1) return 1;
        w->adjustment.ticket=t;
        w->adjustment.deadline=now+60;
        memcpy(out+1,w->adjustment.token,16);
        encode(out+17,8,j->after.credit);
        encode(out+25,4,j->after.end);
        encode(out+29,4,j->day);
    }
    out[0]=0;
    return POSTPONED_REPLY;
}

/* 105, a new firmware: 0 how things stand, 1 and the password, 2 a file comes
 * (native/panel/firmware.h), 3 test it, 4 and its SHA-256 write it, 5 drop it.
 * The reply is that of the root helper. The password is asked for again,
 * because whoever writes a firmware owns the router. Before the writing the
 * records get a backup of their own, which stays with the settings. */
static size_t firmware(Writer *w,const unsigned char *in,size_t n,unsigned char *out,int64_t now)
{
    out[0]=4;
    if (n<67) return 1;
    Ticket t;
    memcpy(&t,in+2,sizeof t);
    if (!admin_authorized(&w->service.admin,&t,now)) { out[0]=2; return 1; }
    const unsigned char action=in[66];
    unsigned char ask[FIRMWARE_REQUEST]={FIRMWARE_READ};
    memset(out+1,0,FIRMWARE_REPLY-1);
    if (action==1) {
        char password[257]={0};
        w->firmware=0;
        if (n<68 || n>67+256 || memchr(in+67,0,n-67)) return 1;
        memcpy(password,in+67,n-67);
        int rc=admin_confirm(&w->service.admin,&w->service.verifier,password,now);
        OPENSSL_cleanse(password,sizeof password);
        if (rc) { out[0]=rc==THROTTLED ? 3 : rc==AUTH_ERROR ? 5 : 2; return 1; }
        w->firmware=now+1800;
        w->sender=t;
        ask[0]=FIRMWARE_DROP;
    } else if (action) {
        if (now>=w->firmware || CRYPTO_memcmp(&w->sender,&t,sizeof t) || n!=(action==4 ? 99U : 67U) || action>5) return 1;
        if (action==2) { out[0]=0; return FIRMWARE_REPLY; }
        ask[0]=action==3 ? FIRMWARE_CHECK : action==4 ? FIRMWARE_WRITE : FIRMWARE_DROP;
        if (action==4) {
            memcpy(ask+1,in+67,32);
            close_recovery(w);
            close_transfer(w);
            /* Repeated tries do not push older backups out. */
            if (records_saved(w->service.billing,FILE_NAME)) { out[0]=STATUS_STORAGE; return 1; }
        }
    } else if (n!=67) return 1;
    if (!switches_firmware(ask,out)) {
        memset(out,0,FIRMWARE_REPLY);
        out[1]=CONTROL_ABSENT;
    }
    if (action==4 || action==5) w->firmware=0;
    out[0]=0;
    return FIRMWARE_REPLY;
}

static size_t postponing(Writer *w,const unsigned char *in,size_t n,unsigned char *out,int64_t now,int today)
{
    sqlite3 *db=w->service.billing;
    out[0]=4;
    if (n!=(in[1]==POSTPONE ? 86u : 74u) || number(in+66)<0) return 1;
    Ticket t;
    memcpy(&t,in+2,sizeof t);
    int rc=admin_authorized(&w->service.admin,&t,now) ? OK : FORBIDDEN;
    if (!rc && in[1]==POSTPONE) {
        /* The highest bit asks to leave out the days without internet. */
        uint32_t asked=(uint32_t)decode32(in+82);
        bool skip=asked>>31;
        int until=(int)(asked&INT32_MAX);
        rc=number(in+74)<0 ? (int)BAD_INPUT :
            postpone_prepare(&w->customer,&w->service.admin,&t,db,now,today,number(in+66),(uint64_t)number(in+74),until,skip);
        Account a={.plan=w->customer.plan};
        int64_t due=0,later=0;
        int months=0,from=0,to;
        if (!rc) {
            months=billing_months(&a,today);
            /* Credit can pay it all. Then nothing is due. */
            if (a.plan.end<today) rc=billing_total(&a,today,1,&due);
            if (!rc && months) {
                billing_month(&a.plan,months+1,&from,&to);
                if (from>until || billing_total(&a,from,1,&later)) from=0,later=0;
            }
        }
        if (!rc) {
            memset(out,0,POSTPONE_REPLY);
            memcpy(out+1,w->customer.token,16);
            encode(out+17,4,(uint64_t)a.plan.end);
            encode(out+21,4,(uint64_t)billing_grace_end(&a.plan));
            out[25]=(unsigned char)months;
            encode(out+26,8,(uint64_t)due);
            encode(out+34,4,(uint64_t)from);
            encode(out+38,8,(uint64_t)later);
            out[46]=(unsigned char)a.plan.anchor;
        }
    } else if (!rc) {
        sqlite3_stmt *q=NULL;
        int step=sqlite3_prepare_v2(db,"SELECT c.id,c.name FROM customer c JOIN ledger l ON l.id=c.id AND "
            "l.rev=(SELECT max(last.rev) FROM ledger last WHERE last.id=c.id) WHERE c.id>?1 AND c.retired=0 AND l.grace>=?2 "
            "ORDER BY c.id",-1,&q,NULL) || sqlite3_bind_int64(q,1,number(in+66)) || sqlite3_bind_int(q,2,PROMISE) ? SQLITE_ERROR : SQLITE_ROW;
        size_t at=7;
        memset(out,0,POSTPONED_REPLY);
        encode(out+3,4,(uint64_t)today);
        while (step==SQLITE_ROW && (step=sqlite3_step(q))==SQLITE_ROW) {
            Entry e;
            int64_t due;
            const char *name=(const char *)sqlite3_column_text(q,1);
            size_t size=name ? strlen(name) : 0;
            if (size>128 || store_latest(db,(uint64_t)sqlite3_column_int64(q,0),&e)) { step=SQLITE_ERROR; break; }
            billing_settled(&e.account,today);
            const Account *a=&e.account;
            enum State is=billing_state(&a->plan,today);
            if (!billing_promised(&a->plan) || (is!=GRACE && is!=EXPIRED) || billing_total(a,today,1,&due)) continue;
            if (at+POSTPONED_ROW+size>POSTPONED_REPLY) { out[2]=1; step=SQLITE_DONE; break; }
            unsigned char *p=out+at;
            int months=billing_months(a,today);
            encode(p,8,a->id);
            encode(p+8,8,a->revision);
            encode(p+16,8,(uint64_t)a->plan.fee);
            encode(p+24,8,(uint64_t)due);
            encode(p+32,4,(uint64_t)a->plan.end);
            encode(p+36,4,(uint64_t)billing_grace_end(&a->plan));
            p[40]=(unsigned char)(months>255 ? 255 : months);
            p[41]=(unsigned char)a->plan.anchor;
            p[42]=is==GRACE;
            p[43]=(unsigned char)size;
            if (size) memcpy(p+POSTPONED_ROW,name,size);
            at+=POSTPONED_ROW+size;
            out[1]++;
        }
        if (sqlite3_finalize(q) || step!=SQLITE_DONE) rc=DB_ERROR;
    }
    OPENSSL_cleanse(&t,sizeof t);
    if (!rc) { out[0]=0; return in[1]==POSTPONE ? POSTPONE_REPLY : POSTPONED_REPLY; }
    out[0]=rc==MISSING ? 1 : rc==FORBIDDEN ? 2 : rc==DB_ERROR || rc==AUTH_ERROR ? 5 : 4;
    return 1;
}

/* 74 lets the device of this session stay signed in. 75 opens a new session
 * with what 74 gave out and gives out a new one, so a device in use never runs
 * out. Both need a date that can be trusted. */
/* A private device epoch is deliberately outside of billing restores. */
static bool device_verifier(const Verifier *source,Verifier *v)
{
    int fd=open("device.epoch",O_RDONLY|O_NOFOLLOW|O_NONBLOCK);
    if (fd<0) {
        if (errno!=ENOENT) return false;
        *v=*source;
        return true;
    }
    struct stat st;
    unsigned char salt[32];
    unsigned size=0;
    bool ok=!fstat(fd,&st) && S_ISREG(st.st_mode) && st.st_uid==geteuid() &&
        !(st.st_mode&0077) && st.st_nlink==1 && st.st_size==32 &&
        read(fd,salt,sizeof salt)==32 && HMAC(EVP_sha256(),source->digest,32,
            salt,sizeof salt,v->digest,&size) && size==32;
    close(fd);
    OPENSSL_cleanse(salt,sizeof salt);
    return ok;
}

static bool forget_devices(void)
{
    unsigned char salt[32];
    if (RAND_bytes(salt,sizeof salt)!=1) return false;
    int dir=open(".",O_RDONLY|O_DIRECTORY);
    if (dir<0) return false;
    unlink("device.epoch.new");
    int fd=open("device.epoch.new",O_CREAT|O_EXCL|O_WRONLY|O_NOFOLLOW,0600);
    bool ok=fd>=0 && write(fd,salt,sizeof salt)==32 && !fsync(fd);
    if (fd>=0 && close(fd)) ok=false;
    if (ok) ok=!rename("device.epoch.new","device.epoch") && !fsync(dir);
    close(dir);
    OPENSSL_cleanse(salt,sizeof salt);
    return ok;
}

static size_t staying(Writer *w,const unsigned char *in,size_t n,unsigned char *out,int64_t now,int64_t wall)
{
    out[0]=4;
    Ticket t;
    Stay s;
    if (in[1]==74) {
        if (n!=67 || in[66]!=1) return 1;
        memcpy(&t,in+2,sizeof t);
        bool allowed=admin_authorized(&w->service.admin,&t,now);
        OPENSSL_cleanse(&t,sizeof t);
        if (!allowed) { out[0]=2; return 1; }
    } else if (n!=2+sizeof s) return 1;
    int latest;
    enum ClockState state;
    out[0]=5;
    if (!clock_now(w,report_day(wall),&latest,&state)) return 1;
    if (state!=CLOCK_READY) { out[0]=STATUS_CLOCK; return 1; }
    size_t size=1;
    Verifier devices={0};
    if (!device_verifier(&w->service.verifier,&devices)) return 1;
    if (in[1]==75) {
        memcpy(&s,in+2,sizeof s);
        int rc=admin_resume(&w->service.admin,&devices,&s,now,wall,&t);
        OPENSSL_cleanse(&s,sizeof s);
        if (rc) { OPENSSL_cleanse(&devices,sizeof devices); out[0]=rc==FORBIDDEN ? 2 : 5; return 1; }
        memcpy(out+1,&t,sizeof t);
        OPENSSL_cleanse(&t,sizeof t);
        size+=sizeof t;
    }
    int issued=admin_stay(&devices,wall,&s);
    OPENSSL_cleanse(&devices,sizeof devices);
    if (issued) return 1;
    memcpy(out+size,&s,sizeof s);
    OPENSSL_cleanse(&s,sizeof s);
    out[0]=0;
    return size+sizeof s;
}

/* 80 gives the owner's phone a key that only watches, and needs a session. 81 is
 * what the phone asks with it, without one. Both need a date that can be trusted. */
static size_t watching(Writer *w,const unsigned char *in,size_t n,unsigned char *out,int64_t now,int64_t wall)
{
    out[0]=4;
    Ticket t;
    Stay key;
    if (in[1]==WATCH_KEY) {
        if (n!=67 || in[66]!=1) return 1;
        memcpy(&t,in+2,sizeof t);
        bool allowed=admin_valid(&w->service.admin,&t,now);
        OPENSSL_cleanse(&t,sizeof t);
        if (!allowed) { out[0]=2; return 1; }
    } else {
        if (n!=2+sizeof key) return 1;
        memcpy(&key,in+2,sizeof key);
        /* The seal first, so that a stranger learns nothing about the clock. */
        int rc=admin_watching(&w->service.verifier,&key,wall);
        OPENSSL_cleanse(&key,sizeof key);
        if (rc) { out[0]=rc==FORBIDDEN ? 2 : 5; return 1; }
    }
    int latest;
    enum ClockState state;
    out[0]=5;
    if (!clock_now(w,report_day(wall),&latest,&state)) return 1;
    if (state!=CLOCK_READY) { out[0]=STATUS_CLOCK; return 1; }
    if (in[1]==WATCH_ASK)
        return watch_reply(w->links.role[1].name,status_line(&w->links),&w->service.verifier,w->service.billing,out,
                           wall,report_day(wall),report_day(wall-86400));
    if (admin_watch(&w->service.verifier,wall,&key)) return 1;
    memcpy(out+1,&key,sizeof key);
    OPENSSL_cleanse(&key,sizeof key);
    out[0]=0;
    return 1+sizeof key;
}

static size_t enforcement(Writer *w,const unsigned char *in,size_t n,unsigned char *out,int64_t now)
{
    out[0]=4;
    if (n!=67 || in[66]!=1) return 1;
    Ticket t;
    memcpy(&t,in+2,sizeof t);
    bool allowed=admin_authorized(&w->service.admin,&t,now);
    OPENSSL_cleanse(&t,sizeof t);
    if (!allowed) { out[0]=2; return 1; }
    AccessState state;
    access_state_read(w->runtime,&state);
    out[0]=0;
    out[1]=(unsigned char)state.mode;
    out[2]=(unsigned char)state.installed;
    encode(out+3,4,state.allowed);
    encode(out+7,4,state.denied);
    encode(out+11,4,state.day);
    out[15]=(unsigned char)state.share;
    return 16;
}

static size_t copy_state(const CopyState *copy,unsigned char *out)
{
    out[0]=(unsigned char)copy->plan;
    encode(out+1,8,(uint64_t)copy->slots[BACKUP_SLOTS-1].saved);
    return 9;
}

/* 49 review picked receipts, 50 review receipts up to a date, 51 review
 * closing customers, 52 confirm the review. A zero token cannot confirm. */
static size_t records(Writer *w,const unsigned char *in,size_t n,unsigned char *out,int64_t now,int today)
{
    out[0]=4;
    if (n<66) return 1;
    Ticket t;
    memcpy(&t,in+2,sizeof t);
    ReportService *s=&w->service;
    RecordReview *r=&w->records;
    const unsigned char *data=in+66;
    size_t size=1;
    int rc=admin_authorized(&s->admin,&t,now) ? BAD_INPUT : FORBIDDEN;
    n-=66;
    if (rc!=FORBIDDEN && in[1]==52 && n==16) {
        enum RecordKind kind;
        int count;
        rc=records_confirm(r,&s->admin,&t,s->billing,FILE_NAME,now,today,data,&kind,&count);
        if (rc!=STALE) {
            /* The slots and records behind these may have moved. */
            close_recovery(w);
            close_transfer(w);
            payment_clear(&w->review);
            customer_clear(&w->customer);
        }
        if (!rc && kind!=RECORD_RECEIPTS) (void)extra_sweep(s->billing);
        if (!rc) {
            out[1]=(unsigned char)kind;
            encode(out+2,4,(uint64_t)count);
            size=6;
        }
        if (rc==DB_ERROR) w->disabled=true;
    } else if (rc!=FORBIDDEN && in[1]==51 && n>=16 && n<=16*RECORDS_PICK && !(n%16)) {
        AccountKey owners[RECORDS_PICK];
        for (size_t i=0;i<n/16;i++) owners[i]=(AccountKey){number(data+16*i),number(data+16*i+8)};
        rc=records_close(r,&s->admin,&t,s->billing,FILE_NAME,now,today,owners,(int)(n/16));
        if (!rc) {
            const CloseImpact *v=&r->closing;
            memcpy(out+1,r->token,16);
            encode(out+17,4,(uint64_t)v->devices);
            encode(out+21,4,(uint64_t)v->receipts);
            encode(out+25,4,(uint64_t)v->end);
            encode(out+29,8,(uint64_t)v->credit);
            encode(out+37,8,(uint64_t)v->taka);
            size=45+copy_state(&r->copy,out+45);
        }
    } else if (rc!=FORBIDDEN && ((in[1]==49 && n>=16 && n<=16*RECORDS_PICK && !(n%16)) ||
               (in[1]==50 && n==12))) {
        if (in[1]==50)
            rc=records_until(r,&s->admin,&t,s->billing,FILE_NAME,now,today,number(data),
                             (int)(decode32(data+8)&INT32_MAX));
        else {
            ReceiptKey keys[RECORDS_PICK];
            for (size_t i=0;i<n/16;i++) keys[i]=(ReceiptKey){number(data+16*i),number(data+16*i+8)};
            rc=records_pick(r,&s->admin,&t,s->billing,FILE_NAME,now,today,keys,(int)(n/16));
        }
        if (!rc) {
            const ReceiptImpact *v=&r->receipts;
            const int fields[]={v->count,v->reversed,v->kept,v->added,v->customers,v->first,v->last};
            memcpy(out+1,r->token,16);
            for (size_t i=0;i<7;i++) encode(out+17+4*i,4,(uint64_t)fields[i]);
            encode(out+45,8,(uint64_t)v->taka);
            encode(out+53,8,(uint64_t)v->month);
            size=61+copy_state(&r->copy,out+61);
        }
    }
    OPENSSL_cleanse(&t,sizeof t);
    out[0]=!rc ? 0 : rc==FORBIDDEN ? 2 : rc==EXISTS ? STATUS_STORAGE :
           rc==DB_ERROR || rc==AUTH_ERROR ? 5 : 4;
    return size;
}

/* 60 review deleting daily usage up to a date, 61 confirm it. Only this
 * writes usage.db here, in one transaction next to the collector's own. */
/* The charts by hour go in the same transaction as the daily usage. */
static bool with_hours(sqlite3 *db)
{
    struct stat st;
    if (lstat(HOURS_NAME,&st)) return errno==ENOENT;
    return S_ISREG(st.st_mode) && st.st_uid==geteuid() && !(st.st_mode&0077) &&
        !sqlite3_exec(db,"ATTACH '" HOURS_NAME "' AS hours",NULL,NULL,NULL);
}

static size_t cleanup(Writer *w,const unsigned char *in,size_t n,unsigned char *out,int64_t now,int today)
{
    out[0]=4;
    if (n!=(in[1]==60 ? 78U : 82U)) return 1;
    Ticket t;
    memcpy(&t,in+2,sizeof t);
    ReportService *s=&w->service;
    CleanupReview *r=&w->cleanup;
    size_t size=1;
    int rc=admin_authorized(&s->admin,&t,now) ? OK : FORBIDDEN;
    bool ready=!rc && open_usage(w);
    if (!rc && in[1]==60) {
        rc=cleanup_review(r,&s->admin,&t,ready ? s->ledger : NULL,now,today,number(in+66),(int)(decode32(in+74)&INT32_MAX));
        if (!rc) {
            const CleanupImpact *v=&r->impact;
            const int fields[]={v->days,v->customers,v->first,v->last,(int)v->rows};
            memcpy(out+1,r->token,16);
            for (size_t i=0;i<5;i++) encode(out+17+4*i,4,(uint64_t)fields[i]);
            encode(out+37,8,(uint64_t)v->up);
            encode(out+45,8,(uint64_t)v->down);
            size=53;
        }
    } else if (!rc) {
        sqlite3 *db=NULL;
        int days;
        if (ready && (sqlite3_open_v2(USAGE_NAME,&db,SQLITE_OPEN_READWRITE|SQLITE_OPEN_NOFOLLOW,NULL) ||
            sqlite3_busy_timeout(db,3000) || sqlite3_exec(db,"PRAGMA trusted_schema=OFF",NULL,NULL,NULL) ||
            !usage_current(db) || !same_file(USAGE_NAME,&w->usage) || !with_hours(db))) { sqlite3_close(db); db=NULL; }
        rc=cleanup_confirm(r,&s->admin,&t,db,now,in+66,&days);
        sqlite3_close(db);
        /* A report that is being read has lost rows. */
        OPENSSL_cleanse(&s->walk,sizeof s->walk);
        OPENSSL_cleanse(&w->bot.report,sizeof w->bot.report);
        if (!rc) {
            out[1]=3;
            encode(out+2,4,(uint64_t)days);
            size=6;
        }
    }
    OPENSSL_cleanse(&t,sizeof t);
    out[0]=!rc ? 0 : rc==FORBIDDEN ? 2 : rc==MISSING ? 1 : rc==EXISTS ? STATUS_STORAGE :
           rc==DB_ERROR || rc==AUTH_ERROR ? 5 : 4;
    return size;
}

/* 25 create, 26 review one slot, 27 restore the reviewed slot, 28 more
 * impact rows, 29 cancel, 30 list, 70 delete one copy. No path is ever accepted. */
static size_t recovery(Writer *w,const unsigned char *in,size_t n,unsigned char *out,int64_t now)
{
    out[0]=4;
    if (in[1]==70 ? n!=75 : in[1]>=27 && in[1]<=29 ? n!=82 : n!=67) return 1;
    Ticket t;
    memcpy(&t,in+2,sizeof t);
    bool allowed=admin_authorized(&w->service.admin,&t,now);
    OPENSSL_cleanse(&t,sizeof t);
    if (!allowed) { out[0]=2; return 1; }
    size_t size=review_reply(w,in,out);
    if (size) return size;
    if (in[1]==30) {
        if (in[66]!=1) return 1;
        BackupInfo list[BACKUP_COUNT];
        backups_list(list);
        for (size_t i=0;i<BACKUP_COUNT;i++) {
            encode(out+1+i*16,8,(uint64_t)list[i].saved);
            encode(out+9+i*16,8,(uint64_t)list[i].bytes);
        }
        out[0]=0;
        return 1+16*BACKUP_COUNT;
    }
    if (in[1]==26) {
        char path[64];
        LedgerImpact v;
        close_recovery(w);
        if (!backup_path(in[66],path)) return 1;
        if (ledger_review_open(FILE_NAME,path,&w->recovery) ||
            ledger_review_read(w->recovery,&v) || RAND_bytes(w->handle,16)!=1) {
            close_recovery(w);
            out[0]=5;
            return 1;
        }
        w->slot=in[66];
        return impact_reply(w,&v,out,now);
    }
    if (in[1]==70) {
        /* Neither a review nor a transfer may go on with a copy that is gone. */
        close_recovery(w);
        close_transfer(w);
        records_clear(&w->records);
        int rc=backup_delete(in[66],number(in+67));
        if (rc) { out[0]=rc==BAD_INPUT ? 4 : 5; return 1; }
    } else if (in[1]==25) {
        if (in[66]!=1) return 1;
        close_recovery(w);
        close_transfer(w);
        if (backup_create(w->service.billing,FILE_NAME)) { out[0]=STATUS_STORAGE; return 1; }
    } else {
        if (!w->recovery || CRYPTO_memcmp(in+66,w->handle,16)) return 1;
        int slot=w->slot,rc=ledger_review_check(w->recovery);
        close_recovery(w);
        if (rc) return 1;
        close_transfer(w);
        rc=backup_restore(&w->service.billing,FILE_NAME,slot);
        if (w->service.billing || !open_ledger(w)) {
            w->disabled=true;
            out[0]=5;
            return 1;
        }
        if (rc) { out[0]=5; return 1; }
        /* Every pending approval refers to the replaced records. */
        payment_clear(&w->review);
        customer_clear(&w->customer);
        records_clear(&w->records);
        OPENSSL_cleanse(&w->portal,sizeof w->portal);
        OPENSSL_cleanse(&w->walk,sizeof w->walk);
        OPENSSL_cleanse(&w->service.admin,sizeof w->service.admin);
        OPENSSL_cleanse(&w->bot,sizeof w->bot);
    }
    out[0]=0;
    out[1]=1;
    return 2;
}
#else
/* Private lab only. Fixed names bound disk use. No download, upload,
 * live activation, caller filenames or overwrite operation. */
static size_t recovery(Writer *w,const unsigned char *in,size_t n,unsigned char *out,int64_t now)
{
    out[0]=4;
    if (in[1]>=27 ? n!=82 : (n!=67 || in[66]!=1)) return 1;
    Ticket t;
    memcpy(&t,in+2,sizeof t);
    bool allowed=admin_authorized(&w->service.admin,&t,now);
    OPENSSL_cleanse(&t,sizeof t);
    if (!allowed) { out[0]=2; return 1; }
    const char *backup="ledger-copy";
    struct stat st;
    if ((in[1]==25 && !lstat(backup,&st)) ||
        (in[1]==26 && (lstat(backup,&st) || !S_ISDIR(st.st_mode) ||
            st.st_uid!=geteuid() || (st.st_mode&0077))) ||
        (in[1]==27 && !lstat("ledger-candidate",&st))) return 1;
    size_t size=review_reply(w,in,out);
    if (size) return size;
    if (in[1]==27) {
        if (!w->recovery || CRYPTO_memcmp(in+66,w->handle,16)) return 1;
        int rc=ledger_review_check(w->recovery);
        close_recovery(w);
        if (rc) return 1;
        rc=ledger_recover(w->service.billing,backup,"ledger-candidate");
        if (rc) { out[0]=5; return 1; }
    } else {
        close_recovery(w);
        if (in[1]==25) {
            if (ledger_snapshot(w->service.billing,backup)) { out[0]=5; return 1; }
        } else {
            LedgerImpact v;
            if (ledger_review_open(FILE_NAME,"ledger-copy/ledger.db",&w->recovery) ||
                ledger_review_read(w->recovery,&v) || RAND_bytes(w->handle,16)!=1) {
                close_recovery(w);
                out[0]=5;
                return 1;
            }
            return impact_reply(w,&v,out,now);
        }
    }
    out[0]=0;
    out[1]=1;
    return 2;
}
#endif

static size_t handle(void *context,unsigned char *in,size_t n,unsigned char *out)
{
    Writer *w=context;
    ReportService *s=&w->service;
    struct timespec now,wall;
    out[0]=5;
    if (w->disabled || !verified(w) || clock_gettime(CLOCK_MONOTONIC,&now) ||
        clock_gettime(CLOCK_REALTIME,&wall) || !report_day(wall.tv_sec)) {
        w->disabled=true;
        close_recovery(w);
#ifdef BILLING_WRITER
        close_transfer(w);
        records_clear(&w->records);
#endif
        payment_clear(&w->review);
        customer_clear(&w->customer);
        OPENSSL_cleanse(&w->walk,sizeof w->walk);
        OPENSSL_cleanse(&s->admin,sizeof s->admin);
        return 1;
    }
    if (w->recovery && (now.tv_sec<w->opened || now.tv_sec-w->opened>=120 ||
        now.tv_sec>=s->admin.expires)) close_recovery(w);
#ifdef BILLING_WRITER
    expire_transfer(w,now.tv_sec);
    if (n>=2 && in[0]==1 && in[1]==104) {
        if (n!=67 || in[66]>3) { out[0]=4; return 1; }
        Ticket t;
        memcpy(&t,in+2,sizeof t);
        bool allowed=admin_authorized(&s->admin,&t,now.tv_sec);
        OPENSSL_cleanse(&t,sizeof t);
        if (!allowed) { out[0]=2; return 1; }
        if (in[66]==1) w->parallel=true;
        if (in[66]==2) {
            if (!forget_devices()) return 1;
            w->parallel=false;
            OPENSSL_cleanse(w->other,sizeof w->other);
            admin_logout(&s->admin,&s->admin.live,now.tv_sec);
        }
        out[0]=0;
        out[1]=w->parallel;
        if (in[66]==3) {
            /* How many browsers are signed in at this moment. */
            out[1]=1;
            for (int i=0;i<3;i++) out[1]+=w->other[i].expires>now.tv_sec;
            /* This one was found among the others, and the first one waits. */
            if (w->waiting>now.tv_sec) out[1]++;
        }
        return 2;
    }
    if (n>=2 && in[0]==1 && in[1]>=STATUS_SYSTEM && in[1]<=STATUS_CUSTOMERS)
        return status_request(&w->links,&s->admin,s->billing,in,n,out,now.tv_sec,report_day(wall.tv_sec));
    if (n>=2 && in[0]==1 && (in[1]==30 || in[1]==70)) return recovery(w,in,n,out,now.tv_sec);
    if (n>=2 && in[0]==1 && in[1]>=36 && in[1]<=41)
        return transfer(w,in,n,out,now.tv_sec,report_day(wall.tv_sec));
    if (n>=66 && in[0]==1 && dated(in[1])) {
        /* An unauthorized caller gets the normal denial further below. */
        Ticket t;
        memcpy(&t,in+2,sizeof t);
        bool allowed=admin_authorized(&s->admin,&t,now.tv_sec);
        OPENSSL_cleanse(&t,sizeof t);
        int latest;
        enum ClockState state;
        if (allowed) {
            if (!clock_now(w,report_day(wall.tv_sec),&latest,&state)) return 1;
            if (state!=CLOCK_READY) { out[0]=STATUS_CLOCK; return 1; }
            if (crowded(in[1])) { out[0]=STATUS_STORAGE; return 1; }
        }
    }
    if (n>=2 && in[0]==1 && in[1]>=49 && in[1]<=52)
        return records(w,in,n,out,now.tv_sec,report_day(wall.tv_sec));
    if (n>=2 && in[0]==1 && (in[1]==60 || in[1]==61))
        return cleanup(w,in,n,out,now.tv_sec,report_day(wall.tv_sec));
    if (n>=2 && in[0]==1 && (in[1]==5 || in[1]==6 || in[1]==45))
        return usage(w,in,n,out,&now,&wall);
    if (n>=2 && in[0]==1 && switches_known(in[1]))
        return switches_request(&s->admin,in,n,out,now.tv_sec);
    if (n>=2 && in[0]==1 && in[1]==PREVIEW)
        return preview_request(&s->admin,s->billing,in,n,out,now.tv_sec,report_day(wall.tv_sec));
    if (n>=2 && in[0]==1 && (in[1]==NEARBY || in[1]==NEARBY_OTHER))
        return nearby_request(w->links.role[1].name,w->links.role[0].name,&s->admin,s->billing,in,n,out,now.tv_sec,wall.tv_sec);
    if (n>=2 && in[0]==1 && in[1]==PROBE)
        return probe_request(&s->admin,in,n,out,now.tv_sec);
    if (n>=2 && in[0]==1 && in[1]==FIND)
        return find_request(&s->admin,s->billing,in,n,out,now.tv_sec,report_day(wall.tv_sec));
    if (n>=2 && in[0]==1 && in[1]==NAMES)
        return names_request(&s->admin,s->billing,in,n,out,now.tv_sec);
    if (n>=2 && in[0]==1 && in[1]==SEEN) {
        struct timespec boot;
        if (clock_gettime(CLOCK_BOOTTIME,&boot)) return 1;
        return seen_request(&w->seen,w->links.role[1].name,&s->admin,s->billing,open_usage(w) ? s->ledger : NULL,
                            in,n,out,now.tv_sec,boot.tv_sec,report_day(wall.tv_sec));
    }
    if (n>=2 && in[0]==1 && in[1]==TOTALS)
        return totals_request(&s->admin,open_usage(w) ? s->ledger : NULL,in,n,out,now.tv_sec,wall.tv_sec);
    if (n>=2 && in[0]==1 && in[1]==DEVICE_TOTALS)
        return device_totals_request(&s->admin,s->billing,open_usage(w) ? s->ledger : NULL,in,n,out,now.tv_sec,wall.tv_sec);
    if (n>=2 && in[0]==1 && in[1]==DRIVE_READ) return copies(w,in,n,out,now.tv_sec);
    if (n>=2 && in[0]==1 && in[1]==HOURS_VIEW)
        return hours_request(&s->admin,open_usage(w) ? s->ledger : NULL,in,n,out,now.tv_sec,wall.tv_sec);
    if (n>=2 && in[0]==1 && in[1]==LIVE)
        return live_request(&w->live,status_wan(&w->links),w->runtime,&s->admin,in,n,out,now.tv_sec);
    if (n>=2 && in[0]==1 && in[1]==MONITOR)
        return monitor_request(&w->live,&s->admin,in,n,out,now.tv_sec);
    if (n>=2 && in[0]==1 && in[1]==72) return foreign(w,in,n,out,now.tv_sec);
    if (n>=2 && in[0]==1 && (in[1]==74 || in[1]==75)) return staying(w,in,n,out,now.tv_sec,wall.tv_sec);
    if (n>=2 && in[0]==1 && (in[1]==WATCH_KEY || in[1]==WATCH_ASK)) return watching(w,in,n,out,now.tv_sec,wall.tv_sec);
    if (n>=2 && in[0]==1 && (in[1]==CODE_READ || in[1]==CODE_SAVE)) return guest_codes(w,in,n,out,now.tv_sec);
    if (n>=2 && in[0]==1 && in[1]==CONFLICTS) return conflicts_request(&w->conflicts,&s->admin,in,n,out,now.tv_sec,!narrow());
    if (n>=2 && in[0]==1 && in[1]>=CARD_READ && in[1]<=BOOK)
        return extra_request(&w->text,&s->admin,s->billing,in,n,out,now.tv_sec,report_day(wall.tv_sec),!narrow());
    if (n>=2 && in[0]==1 && in[1]==FIRMWARE) return firmware(w,in,n,out,now.tv_sec);
    if (n>=2 && in[0]==1 && (in[1]==JOURNAL || in[1]==STATEMENT))
        return journal_request(w,in,n,out,now.tv_sec,report_day(wall.tv_sec));
    if (n>=2 && in[0]==1 && in[1]==LAST_BATCH)
        return last_batch(w,in,n,out,now.tv_sec);
    if (n>=2 && in[0]==1 && in[1]==PLAN_BATCH)
        return batch_request(w,in,n,out,now.tv_sec,report_day(wall.tv_sec));
    if (n>=2 && in[0]==1 && in[1]==DUES)
        return dues_request(w,in,n,out,now.tv_sec,report_day(wall.tv_sec));
    if (n>=2 && in[0]==1 && in[1]==TARIFF)
        return tariff_request(w,in,n,out,now.tv_sec,report_day(wall.tv_sec));
    if (n>=2 && in[0]==1 && (in[1]==POSTPONE || in[1]==POSTPONED))
        return postponing(w,in,n,out,now.tv_sec,report_day(wall.tv_sec));
    if (n>=2 && in[0]==1 && in[1]>=QR_READ && in[1]<=TOLD_REFUSE)
        return told_request(&w->qr,&s->admin,s->billing,in,n,out,now.tv_sec,report_day(wall.tv_sec),!narrow());
    if (n>=2 && in[0]==1 && in[1]>=WORDS_READ && in[1]<=WORDS_PAGE)
        return wording_request(&w->words,&s->admin,s->billing,in,n,out,now.tv_sec,wall.tv_sec,report_day(wall.tv_sec),!narrow());
    if (n>=2 && in[0]==1 && in[1]>=BOT_READ && in[1]<=BOT_TAKE)
        return bot_request(&s->admin,&w->bot.admin,&s->verifier,w->runtime,in,n,out,now.tv_sec,wall.tv_sec,!narrow());
    if (n>=2 && in[0]==1 && in[1]==46) return enforcement(w,in,n,out,now.tv_sec);
#endif
    if (n>=2 && in[0]==1 && in[1]>=25 && in[1]<=29) return recovery(w,in,n,out,now.tv_sec);
    if (n>=2 && in[0]==1 && in[1]>=22 && in[1]<=24)
        return preferences(w,in,n,out,now.tv_sec);
    if (n>=2 && in[0]==1 && in[1]>=14 && in[1]<=21)
        return customer(w,in,n,out,now.tv_sec,report_day(wall.tv_sec));
    if (n>=2 && in[0]==1 && in[1]==12) {
        out[0]=4;
        if (n!=82 || number(in+66)<=0 || number(in+74)<=0) return 1;
        Ticket t;
        memcpy(&t,in+2,sizeof t);
        bool allowed=admin_authorized(&s->admin,&t,now.tv_sec);
        OPENSSL_cleanse(&t,sizeof t);
        if (!allowed) { out[0]=2; return 1; }
        PaymentNote note;
        int result=note_read(s->billing,number(in+66),number(in+74),&note);
        if (result) { out[0]=result==MISSING ? 1 : 5; return 1; }
        out[0]=0;
        memcpy(out+1,in+66,16);
        out[17]=note.method;
        out[18]=(unsigned char)strlen(note.reference);
        memcpy(out+19,note.reference,NOTE_BYTES);
        return 211;
    }
    if (n>=2 && in[0]==1 && (in[1]==11 || in[1]==13))
        return collection(w,in,n,out,now.tv_sec,report_day(wall.tv_sec));
    if (n<2 || in[0]!=1 || (in[1]!=PREPARE && in[1]!=CONFIRM)) {
        size_t size=report_request(s,in,n,out,now.tv_sec,wall.tv_sec);
        if (n>=2 && !out[0] && (in[1]==1 || in[1]==2)) {
            close_recovery(w);
#ifdef BILLING_WRITER
            close_transfer(w);
            records_clear(&w->records);
#endif
#ifdef BILLING_WRITER
            w->qr=(QrDraft){0};
            w->words.used=0;
#endif
            OPENSSL_cleanse(&w->portal,sizeof w->portal);
            payment_clear(&w->review);
            customer_clear(&w->customer);
            OPENSSL_cleanse(&w->walk,sizeof w->walk);
        }
        return size;
    }
    out[0]=4;
    if ((in[1]==PREPARE ? (n<92 || n>93+NOTE_BYTES) : n!=90) || number(in+66)<=0) return 1;
    PaymentNote note={0};
    if (in[1]==PREPARE && n>92) {
        if (in[90]==UNDO || memchr(in+93,0,n-93)) return 1;
        note.method=in[92];
        memcpy(note.reference,in+93,n-93);
        if (!note_valid(&note)) return 1;
    }
    sqlite3_int64 owner=number(in+66);
    int day=report_day(wall.tv_sec);
    Ticket ticket;
    memcpy(&ticket,in+2,sizeof ticket);
    int rc=BAD_INPUT;
    size_t size=1;
    if (in[1]==PREPARE) {
        int64_t revision=number(in+74),amount=number(in+82);
        int of=0;
#ifdef BILLING_WRITER
        if (in[90]==PAY && in[91]==DAILY) of=told_day(owner,revision,amount,day);
#endif
        if (revision>=0 && amount>=0 && in[90]>=PAY && in[90]<=UNDO && in[91]<=DAILY)
            rc=payment_prepare_of(&w->review,&s->admin,&ticket,s->billing,now.tv_sec,day,of,
                               owner,revision,(enum Operation)in[90],amount,(enum Basis)in[91]);
        if (!rc) {
            w->review.note=note;
            report_entry(out+1,&w->review.entry);
            memcpy(out+81,w->review.token,PAYMENT_TOKEN);
            size=97;
        }
    } else {
        Entry e;
        bool duplicate=false;
        rc=payment_confirm(&w->review,&s->admin,&ticket,s->billing,now.tv_sec,day,
                           owner,in+74,&e,&duplicate);
        if (!rc) {
            report_entry(out+1,&e);
            out[81]=duplicate;
            size=82;
        }
    }
    OPENSSL_cleanse(&ticket,sizeof ticket);
    if (rc==DB_ERROR) w->disabled=true;
    out[0]=!rc ? 0 : rc==MISSING ? 1 : rc==FORBIDDEN ? 2 : rc>0 ? 4 : 5;
    return size;
}

#ifdef BILLING_WRITER
/* Puts the desk of the bot in the place of the panel's, and back. */
static void change_desks(Writer *w)
{
    Desk now={.admin=w->service.admin,.review=w->review,.customer=w->customer,.records=w->records,.walk=w->walk,.report=w->service.walk};
    w->service.admin=w->bot.admin;
    w->review=w->bot.review;
    w->customer=w->bot.customer;
    w->records=w->bot.records;
    w->walk=w->bot.walk;
    w->service.walk=w->bot.report;
    w->bot=now;
    OPENSSL_cleanse(&now,sizeof now);
}

/* The ticket decides. That of the bot opens only what bot_allowed names. */
static bool from_bot(Writer *w,const unsigned char *in,size_t n)
{
    struct timespec now;
    Ticket t;
    if (n<66 || in[0]!=1 || !bot_allowed(in[1]) || clock_gettime(CLOCK_MONOTONIC,&now)) return false;
    memcpy(&t,in+2,sizeof t);
    bool yes=admin_valid(&w->bot.admin,&t,now.tv_sec);
    OPENSSL_cleanse(&t,sizeof t);
    return yes;
}
#endif

static size_t dispatch(void *context,unsigned char *in,size_t n,unsigned char *out)
{
#ifdef BILLING_WRITER
    bool bot=from_bot(context,in,n);
    Writer *w=context;
    Admin primary=w->service.admin;
    Admin *selected=NULL;
    bool login=n>=2 && in[0]==1 && (in[1]==1 || in[1]==75);
    bool end=n==67 && in[0]==1 && in[1]==104 && in[66]==2;
    if (bot) change_desks(context);
    else if (w->parallel && !login && n>=66 && in[0]==1) {
        for (int i=0;i<3;i++) {
            if (w->other[i].expires && !CRYPTO_memcmp(&w->other[i].live,in+2,sizeof(Ticket))) {
                selected=&w->other[i];
                w->service.admin=*selected;
                w->waiting=primary.expires;
                selected->expires=0;
                break;
            }
        }
    }
#endif
    size_t size=handle(context,in,n,out);
#ifdef BILLING_WRITER
    w->waiting=0;
    if (bot) change_desks(context);
    else if (selected) {
        if (!end || out[0]) {
            *selected=w->service.admin;
            w->service.admin=primary;
        } else {
            /* Preserve the global password throttle even on logout. */
            primary.expires=primary.limit=0;
            OPENSSL_cleanse(&primary.live,sizeof primary.live);
            w->service.admin=primary;
        }
    } else if (login && !out[0] && w->parallel && primary.expires>w->service.admin.last) {
        int slot=0;
        for (int i=1;i<3;i++) if (w->other[i].expires<w->other[slot].expires) slot=i;
        w->other[slot]=primary;
    }
    OPENSSL_cleanse(&primary,sizeof primary);
    /* A failed store never recovers inside this process. Send the reply, then
     * leave. Bounded procd respawn reopens and checks the file from scratch. */
    if (((Writer *)context)->disabled) raise(SIGTERM);
#endif
    return size;
}

int main(int argc,char **argv)
{
#ifdef BILLING_WRITER
    /* Optional management, customer and WAN device names for the overview. */
    bool named=argc==7;
    if (named) argc=4;
#endif
    if (argc!=4 || strcmp(argv[1],ACTION) || argv[2][0]!='/' ||
        argv[3][0]!='/' || !geteuid() || !getegid()) return 1;
    umask(0077);
    int dir=state_lock(argv[2]);
#ifdef BILLING_WRITER
    if (dir<0) return refuse("kahaf","the folder of the records is missing, belongs to another account, is open to others, or is in use");
#else
    if (dir<0) return 1;
#endif
    Writer w={0};
    ReportService *s=&w.service;
#ifdef BILLING_WRITER
    if (named) status_links(&w.links,argv+4);
    /* Leftovers never block billing. Each backup request checks again. */
    (void)backups_settle();
    w.runtime=argv[3];
#endif
    bool ok=load_verifier(&s->verifier) && open_ledger(&w);
#ifdef BILLING_WRITER
    if (!ok) (void)refuse("kahaf","the owner account or the records cannot be opened");
    ok=ok && service_loop_idle(argv[3],dispatch,idle,&w);
    if (w.disabled) ok=false;
    close_transfer(&w);
#else
    ok=ok && service_loop(argv[3],dispatch,&w);
#endif
    close_recovery(&w);
    if (s->billing) sqlite3_close(s->billing);
    if (s->ledger) sqlite3_close(s->ledger);
    OPENSSL_cleanse(&w,sizeof w);
    close(dir);
    return ok ? 0 : 1;
}
