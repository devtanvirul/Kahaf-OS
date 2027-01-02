/* Customer notices over plain HTTP on one customer interface. One process,
 * bounded connections, no accounts or cookies and no route to the admin
 * panel. It never changes a firewall, DNS, DHCP or address setting. */
#define _GNU_SOURCE
#include "http.h"
#include "identity.h"
#include "guard.h"
#include "crowd.h"
#include "attempts.h"
#include "guest_code.h"
#include "../enforce/gate.h"
#include "management.h"
#include "look.h"
#include "portal_settings.h"
#include "payment_note.h"
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <net/if.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/random.h>
#include <sys/resource.h>
#include <sys/sendfile.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define STORE "billing.db"
enum { CLIENTS=96, PER_PEER=16, PAGES=64, PAGES_PER_PEER=4, BODY_MAX=65536,
       REQUEST_MS=5000, TOTAL_MS=10000, PAGE_MS=600000 };
#define BUSY_AGAIN 30 /* seconds */
#ifndef SENT_AGAIN /* While the owner looks for a payment. Shorter only in tests. */
#define SENT_AGAIN 15
#endif
#ifndef NOTICE_AGAIN /* Shorter only in tests/portal_service.sh. */
#define NOTICE_AGAIN 60 /* A new page folds the payment details, so leave time to read them. */
#endif

typedef struct {
    int fd;
    uint32_t peer;
    bool behind; /* Came through the router of a customer. */
    int64_t opened;
    enum { READING, SENDING, CLOSING } state;
    size_t used,sent,size;
    char *out;
    int file;       /* A picture that follows the head, while rest counts. */
    size_t rest;
    char in[HEAD_MAX+FORM_BYTES+1];
} Client;

/* What one displayed page showed, kept here and never sent. */
typedef struct {
    int64_t until;
    uint32_t peer;
    uint8_t mac[6];
    char token[TOKEN+1];
    struct stat store;
    Notice shown;
} Page;

static struct {
    const char *interface,*other,*address,*leases,*state;
    unsigned index;
    int port,listener;
    uint32_t ip;
    char host[32];
} portal;
static Client clients[CLIENTS];
static Page pages[PAGES];
static volatile sig_atomic_t stopping;

static void stop(int signo) { (void)signo; stopping=1; }

static int64_t ticks(void)
{
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC,&t)) abort();
    return (int64_t)t.tv_sec*1000+t.tv_nsec/1000000;
}

/* It makes no statement about an account or the internet. The
 * 403 is for a device whose address belongs to another one, see show(). */
static const struct { int status; const char *reason; enum Word title,text; } plain[]={
    {200,"OK",W_NO_NOTICE,W_NO_NOTICE_TEXT},
    {400,"Bad Request",W_REFUSED,W_REFUSED_TEXT},
    {403,"Forbidden",W_STRANGE,W_STRANGE_TEXT},
    {404,"Not Found",W_NOWHERE,W_NOWHERE_TEXT},
    {405,"Method Not Allowed",W_REFUSED,W_REFUSED_TEXT},
    {409,"Conflict",W_OLD,W_OLD_TEXT},
    {431,"Request Header Fields Too Large",W_REFUSED,W_REFUSED_TEXT},
    {503,"Service Unavailable",W_BUSY,W_BUSY_TEXT}
};
static Words words; /* read for every page, so a change shows at once */

/* Tells the rules in enforce/gate.c what to do with the reminder of this device. */
static void sign(Client *c,enum GateSign value)
{
    int field=(int)value<<2;
    (void)setsockopt(c->fd,IPPROTO_IP,IP_TOS,&field,sizeof field);
}

/* With again the browser goes to this path after so many seconds. */
static void head(FILE *f,int status,const char *reason,size_t size,int again,const char *to)
{
    fprintf(f,"HTTP/1.1 %d %s\r\nContent-Type: text/html; charset=utf-8\r\nContent-Length: %zu\r\n"
        "Connection: close\r\nCache-Control: no-store\r\n"
        "Content-Security-Policy: default-src 'none'; style-src 'unsafe-inline'; img-src 'self'; font-src 'self'; form-action 'self'; "
        "frame-ancestors 'none'; base-uri 'none'\r\nX-Frame-Options: DENY\r\n"
        "X-Content-Type-Options: nosniff\r\nReferrer-Policy: same-origin\r\n",status,reason,size);
    if (again) fprintf(f,"Refresh: %d; url=%s\r\n",again,to);
    if (status==302) fprintf(f,"Location: http://%s/\r\n",portal.host);
    if (status==303) fprintf(f,"Location: %s\r\n",to);
    fprintf(f,"%s\r\n",status==503 ? "Retry-After: 30\r\n" :
        status==405 ? "Allow: GET, POST\r\n" : "");
}

static void finish(Client *c,int status,const char *reason,const char *body,size_t size,int again,const char *to)
{
    FILE *f=open_memstream(&c->out,&c->size);
    if (f) {
        head(f,status,reason,size,again,to);
        fwrite(body,1,size,f);
        if (fclose(f)) { free(c->out); c->out=NULL; c->size=0; }
    }
    c->state=SENDING;
}

static void neutral(Client *c,int status)
{
    size_t i=0;
    while (plain[i].status!=status) i++;
    char *body=NULL;
    size_t size=0;
    FILE *f=open_memstream(&body,&size);
    /* Also without its folder this page has its standard words. */
    (void)!chdir(portal.state);
    (void)words_read(&words);
    PortalPrefs prefs={.words=&words};
    int rc=f ? portal_render_note(f,&prefs,plain[i].title,plain[i].text) : DB_ERROR;
    if (f && fclose(f)) rc=DB_ERROR;
    finish(c,status,plain[i].reason,body,rc ? 0 : size,
        status==503 ? BUSY_AGAIN : 0,"/");
    free(body);
}

/* Whatever is wrong here must not keep a phone from its internet. A page
 * that says nothing about the bill ends the reminder, a request that cannot
 * be read was for somebody else. */
static void plainly(Client *c,int status)
{
    if (status==200 || status==403 || status==503) sign(c,SIGN_CLOSE);
    if (status==400 || status==431) sign(c,SIGN_WAVE);
    neutral(c,status);
}

static bool private_store(struct stat *st)
{
    struct stat dir;
    return !chdir(portal.state) && !lstat(".",&dir) && dir.st_uid==geteuid() && !(dir.st_mode&0077) &&
        !lstat(STORE,st) && S_ISREG(st->st_mode) && st->st_uid==geteuid() &&
        !(st->st_mode&0077) && st->st_nlink==1;
}

/* A short-lived connection per request, so a restored file is always picked
 * up. Reading takes only a shared lock. The full integrity check stays in the
 * writer, which would otherwise wait for every page view. */
static sqlite3 *store(bool write,struct stat *id)
{
    sqlite3 *db=NULL;
    sqlite3_stmt *q=NULL;
    struct stat now;
    int moved=1;
    bool ok=private_store(id) &&
        !sqlite3_open_v2(STORE,&db,(write ? SQLITE_OPEN_READWRITE : SQLITE_OPEN_READONLY)|SQLITE_OPEN_NOFOLLOW,NULL) &&
        !sqlite3_busy_timeout(db,write ? 1000 : 500) &&
        !sqlite3_exec(db,"PRAGMA trusted_schema=OFF; PRAGMA foreign_keys=ON; PRAGMA synchronous=EXTRA",NULL,NULL,NULL) &&
        (write || !sqlite3_exec(db,"PRAGMA query_only=ON",NULL,NULL,NULL)) &&
        !sqlite3_prepare_v2(db,"SELECT 1 FROM pragma_application_id,pragma_user_version,pragma_journal_mode "
            "WHERE application_id=1262572358 AND user_version=2 AND journal_mode='delete'",-1,&q,NULL) &&
        sqlite3_step(q)==SQLITE_ROW;
    if (sqlite3_finalize(q)) ok=false;
    ok=ok && !sqlite3_file_control(db,"main",SQLITE_FCNTL_HAS_MOVED,&moved) && !moved &&
        private_store(&now) && now.st_dev==id->st_dev && now.st_ino==id->st_ino;
    if (ok) return db;
    sqlite3_close(db);
    return NULL;
}

static bool current(const struct stat *id)
{
    struct stat now;
    return private_store(&now) && now.st_dev==id->st_dev && now.st_ino==id->st_ino;
}

typedef struct {
    LeaseTable leases;
    uint64_t now;
    int day;
    uint8_t mac[6];
} Witness;

/* Identity comes from the socket, the kernel and the DHCP server only. */
static enum Seen witness(uint32_t peer,Witness *w)
{
    struct timespec t;
    struct tm calendar;
    if (!clock_trusted() || clock_gettime(CLOCK_REALTIME,&t) || t.tv_sec<=0) return UNCERTAIN;
    time_t local=t.tv_sec+21600;
    if (!gmtime_r(&local,&calendar)) return UNCERTAIN;
    w->now=(uint64_t)t.tv_sec;
    w->day=(calendar.tm_year+1900)*10000+(calendar.tm_mon+1)*100+calendar.tm_mday;
    enum Seen seen=neighbour(portal.index,peer,w->mac);
    return seen==KNOWN ? leases_for(portal.leases,peer,w->mac,w->now,&w->leases) : seen;
}

static bool random_token(char out[TOKEN+1])
{
    unsigned char raw[TOKEN/2];
    if (getrandom(raw,sizeof raw,0)!=(ssize_t)sizeof raw) return false;
    for (size_t i=0;i<sizeof raw;i++) snprintf(out+2*i,3,"%02x",raw[i]);
    return true;
}

/* Several open tabs work. One address cannot push out everybody else. */
static Page *slot(uint32_t peer,int64_t now)
{
    Page *own=NULL,*oldest=pages;
    int count=0;
    for (Page *p=pages;p<pages+PAGES;p++) {
        if (p->until<=now) memset(p,0,sizeof *p);
        if (p->until<oldest->until) oldest=p;
        if (p->until && p->peer==peer) {
            count++;
            if (!own || p->until<own->until) own=p;
        }
    }
    return count>=PAGES_PER_PEER ? own : oldest;
}

/* A match uses up every page of this address, whatever happens next. */
static bool claim(uint32_t peer,const char *body,int64_t now,Page *out)
{
    bool found=false;
    if (memcmp(body,"token=",6)) return false;
    for (Page *p=pages;p<pages+PAGES;p++) {
        if (p->peer!=peer || p->until<=now) continue;
        unsigned diff=0;
        for (int i=0;i<TOKEN;i++) diff|=(unsigned char)(p->token[i]^body[6+i]);
        if (!diff) { *out=*p; found=true; }
    }
    for (Page *p=pages;found && p<pages+PAGES;p++) if (p->peer==peer) memset(p,0,sizeof *p);
    return found;
}

/* What a visit to the pages about a payment shows. HOME stands for the notice. */
static enum Route paying(sqlite3_int64 owner,int day,enum Route route,Notice *n,const PortalPrefs *p,Claim *claim,enum ClaimView *view)
{
    bool known=!claim_read(owner,claim),pays=portal_pays(p,n->access);
    if (n->access==ALLOW) {
        /* The payment is in the account now, or the plan was changed for it. */
        if (route!=SENT || !known || claim->state!=CLAIM_WAITS || claim->revision>=(int64_t)n->revision ||
            billing_days(claim->day,day)>CLAIM_DAYS) return HOME;
        *view=CLAIM_FOUND;
        return SENT;
    }
    if (n->access!=ALLOW_GRACE && n->access!=NOTICE_ONLY) return HOME;
    n->spent=known && claim_spent(claim,day);
    if (known && claim_open(claim,(int64_t)n->revision)) {
        *view=CLAIM_LOOKING;
        return n->access==ALLOW_GRACE && route==HOME ? HOME : SENT;
    }
    if (known && claim->state==CLAIM_REFUSED && claim->revision==(int64_t)n->revision && n->access==NOTICE_ONLY && route==HOME) {
        *view=CLAIM_MISSED;
        return SENT;
    }
    return route==PAID && pays && !n->spent ? PAID : HOME;
}

/* guest is what the field for the code says, or GUEST_NONE for a plain visit.
 * typed and why belong to a form about a payment that was not accepted. */
static int show(Client *c,enum Route route,enum GuestView guest,const Typed *typed,enum Word why)
{
    Witness w,again;
    struct stat id;
    enum Seen seen=witness(c->peer,&w);
    if (seen!=KNOWN) return seen==STRANGER ? 403 : 503;
    sqlite3 *db=store(false,&id);
    if (!db) return 503;
    Station station;
    Notice notice={0};
    PortalSettings settings;
    int rc=portal_resolve(db,&w.leases,w.now,c->peer,w.mac,&station);
    if (!rc) rc=portal_display(db,&station,w.day,&notice,&settings);
    bool blocked=!rc && notice.access==DENY,off=blocked || rc==MISSING;
    bool ended=!rc && route==DONE && (notice.access==ALLOW || notice.access==ALLOW_GRACE);
    bool fine=!rc && notice.access==ALLOW && !ended;
    if (off || notice.access==ALLOW) rc=portal_settings_read(db,&settings);
    bool stranger=off && !blocked;
    if (!stranger || rc || !guest_offered(db,w.day)) guest=GUEST_NONE;
    else if (!guest) guest=route==GUEST ? GUEST_FIELD : GUEST_LINK;
    if (sqlite3_close(db) || !current(&id) || rc) return 503;
    /* The address must not have changed hands while the page was made. */
    seen=witness(c->peer,&again);
    if (seen!=KNOWN || memcmp(w.mac,again.mac,6)) return seen==UNCERTAIN ? 503 : 403;
    PortalPrefs prefs;
    char scratch[PORTAL_MAX+1],token[TOKEN+1]={0},*body=NULL;
    if (!portal_decode(settings.data,scratch,&prefs)) return 503;
    /* A damaged file must not hide the bill. */
    PayQr qr;
    if (payqr_read(&qr)) prefs.qr=&qr;
    (void)words_read(&words);
    prefs.words=&words;
    Claim claim;
    enum ClaimView view=CLAIM_LOOKING;
    enum Route about=off || ended ? HOME : paying(station.owner,w.day,route,&notice,&prefs,&claim,&view);
    if ((route==PAID || route==SENT) && about!=route) {
        finish(c,303,"See Other","",0,0,about==SENT ? "/sent" : notice.spent ? "/bill" : "/");
        return 0;
    }
    if (route==BILL && about==SENT) {
        finish(c,303,"See Other","",0,0,"/sent");
        return 0;
    }
    if ((route==DONE && !ended) || (route==GUEST && guest<GUEST_FIELD) || (route==WELCOME && !fine)) {
        finish(c,303,"See Other","",0,0,"/");
        return 0;
    }
    bool grace=notice.access==ALLOW_GRACE,timed=grace && route==HOME;
    size_t size=0;
    bool plain_page=about==HOME;
    if ((!ended && plain_page && notice.pending && !random_token(token))) return 503;
    FILE *f=open_memstream(&body,&size);
    if (!f) return 503;
    rc=about==PAID ? portal_render_tell(f,&notice,&prefs,typed,why) : about==SENT ? portal_render_claim(f,&notice,&prefs,&claim,view) :
        off ? portal_render_off(f,&prefs,blocked ? &notice : NULL,w.mac,guest) : fine ? portal_render_on(f,&notice,&prefs,route==WELCOME) : ended ? portal_render_done(f,&prefs,grace) :
        portal_render_page(f,&notice,&prefs,timed ? PAGE_TIMED : route==HOME && !grace && notice.months ? PAGE_BRIEF : PAGE_OPEN,notice.pending ? token : NULL);
    if (fclose(f) || rc || !size || size>BODY_MAX) {
        free(body);
        return 503;
    }
    if (notice.pending && !ended && plain_page) {
        int64_t now=ticks();
        Page *p=slot(c->peer,now);
        *p=(Page){.until=now+PAGE_MS,.peer=c->peer,.store=id,.shown=notice};
        memset(p->shown.name,0,sizeof p->shown.name);
        memset(p->shown.phone,0,sizeof p->shown.phone);
        memcpy(p->mac,w.mac,6);
        memcpy(p->token,token,sizeof token);
    }
    if (ended && grace && c->behind) crowd_closed(c->peer,ticks());
    if (ended || fine) sign(c,SIGN_CLOSE);
    else if (grace) sign(c,SIGN_HOLD);
    /* A payment or a registration then shows by itself. The reminder goes away.
     * Nothing moves while somebody types a code. */
    finish(c,off ? 403 : 200,off ? "Forbidden" : "OK",body,size,
        about==PAID || (about==SENT && view==CLAIM_FOUND) ? 0 : about==SENT ? (view==CLAIM_LOOKING ? SENT_AGAIN : NOTICE_AGAIN) :
        timed ? prefs.seconds : guest>=GUEST_FIELD ? 0 : off || notice.access==NOTICE_ONLY ? NOTICE_AGAIN : 0,timed ? "/done" : about==SENT && view==CLAIM_LOOKING ? "/sent" : "/");
    free(body);
    return 0;
}

/* The reminder leads every web connection of a device here for a moment, also
 * those of its apps. A device that has internet belongs to their site. */
static enum Access access_now(uint32_t peer)
{
    Witness w;
    struct stat id;
    if (witness(peer,&w)!=KNOWN) return DENY;
    sqlite3 *db=store(false,&id);
    if (!db) return DENY;
    Station station;
    Notice notice={0};
    PortalSettings settings;
    int rc=portal_resolve(db,&w.leases,w.now,peer,w.mac,&station);
    if (!rc) rc=portal_display(db,&station,w.day,&notice,&settings);
    return !sqlite3_close(db) && !rc ? notice.access : DENY;
}

static bool online(uint32_t peer)
{
    enum Access access=access_now(peer);
    return access==ALLOW || access==ALLOW_GRACE;
}

/* A check from behind a router in the grace period. Unlike a phone here it
 * cannot be let through to its server without the others behind that router,
 * so the page answers as the server does. Only for a customer whose internet is
 * on. A browser is always led to the page, because somebody opened it. */
static bool settled(Client *c,const Ask *ask)
{
    if (!c->behind || ask->browser) return false;
    enum Access access=access_now(c->peer);
    if (access!=ALLOW && access!=ALLOW_GRACE) return false;
    bool android=strstr(ask->path,"/generate_204") || strstr(ask->path,"/gen_204");
    uint32_t kind=2166136261u;
    for (const char *s=ask->agent;*s;s++) kind=(kind^(unsigned char)*s)*16777619u;
    if (access==ALLOW_GRACE && !crowd_passes(c->peer,kind+android,!android,ticks())) return false;
    const char *body=strstr(ask->path,"/connecttest.txt") ? "Microsoft Connect Test" :
        strstr(ask->path,"/ncsi.txt") ? "Microsoft NCSI" :
        "<HTML><HEAD><TITLE>Success</TITLE></HEAD><BODY>Success</BODY></HTML>";
    FILE *f=open_memstream(&c->out,&c->size);
    if (f) {
        if (android) fputs("HTTP/1.1 204 No Content\r\n",f);
        else fprintf(f,"HTTP/1.1 200 OK\r\nContent-Type: text/%s\r\n",*body=='<' ? "html" : "plain");
        fprintf(f,"Content-Length: %zu\r\nConnection: close\r\nCache-Control: no-store\r\n\r\n%s",
            android ? 0 : strlen(body),android ? "" : body);
        if (fclose(f)) { free(c->out); c->out=NULL; c->size=0; }
    }
    c->state=SENDING;
    return true;
}

/* The same address again, with the same method. The rules let it through now. */
static void onward(Client *c,const Ask *ask)
{
    sign(c,SIGN_WAVE);
    FILE *f=open_memstream(&c->out,&c->size);
    if (f) {
        fprintf(f,"HTTP/1.1 307 Temporary Redirect\r\nContent-Length: 0\r\nConnection: close\r\n"
            "Cache-Control: no-store\r\nLocation: http://%s%s\r\n\r\n",ask->site,ask->path);
        if (fclose(f)) { free(c->out); c->out=NULL; c->size=0; }
    }
    c->state=SENDING;
}

static int acknowledge(Client *c,const char *body)
{
    Page page;
    if (!claim(c->peer,body,ticks(),&page)) return 409;
    struct stat id;
    if (!private_store(&id)) return 503;
    int guard=store_guard(300);
    if (guard<0) return 503;
    /* With the guard held no restore can replace the file, so the journal of
     * this commit always belongs to the current store. */
    int result=503;
    sqlite3 *db=store(true,&id);
    if (db) {
        Witness w;
        Station station;
        enum Seen seen=witness(c->peer,&w);
        if (id.st_dev!=page.store.st_dev || id.st_ino!=page.store.st_ino) result=409;
        else if (seen!=KNOWN || memcmp(w.mac,page.mac,6)) result=seen==UNCERTAIN ? 503 : 403;
        else {
            int rc=portal_resolve(db,&w.leases,w.now,c->peer,w.mac,&station);
            if (!rc) rc=portal_ack(db,&station,w.day,&page.shown);
            result=!rc ? 303 : rc==MISSING ? 403 : rc==STALE ? 409 : 503;
        }
        if (sqlite3_close(db)) abort();
    }
    close(guard);
    return result;
}

/* The value of the only field of the form. Browsers write a space as + and
 * other signs as % with two digits. */
static sqlite3_int64 typed(const char *body,size_t size)
{
    char text[BODY_BYTES+1];
    size_t n=0;
    if (size<5 || memcmp(body,"code=",5)) return 0;
    for (size_t i=5;i<size;i++) {
        char ch=body[i]=='+' ? ' ' : body[i];
        if (ch=='%') {
            char hex[]={i+1<size ? body[i+1] : 0,i+2<size ? body[i+2] : 0,0},*end;
            if (strspn(hex,"0123456789abcdefABCDEF")!=2) return 0;
            ch=(char)strtol(hex,&end,16);
            i+=2;
        }
        if (!ch) return 0;
        text[n++]=ch;
    }
    text[n]=0;
    return guest_number(text);
}

/* A device that is not registered yet, with the code of a free customer. Like
 * everywhere here its identity comes from the kernel, never from the form. */
static int join(Client *c,const char *body,size_t size)
{
    struct stat id;
    int64_t now=ticks();
    if (!private_store(&id)) return 503;
    int guard=store_guard(300);
    if (guard<0) return 503;
    int result=503;
    enum GuestView view=GUEST_NONE;
    sqlite3 *db=store(true,&id);
    if (db) {
        Witness w;
        Station station;
        enum Seen seen=witness(c->peer,&w);
        if (seen!=KNOWN) result=seen==STRANGER ? 403 : 503;
        else {
            int rc=portal_resolve(db,&w.leases,w.now,c->peer,w.mac,&station);
            if (!rc) result=303; /* Registered meanwhile, or the form was sent twice. */
            else if (rc==MISSING && attempts_spent(w.mac,now)) view=GUEST_WAIT;
            else if (rc==MISSING) {
                char mac[13];
                for (int i=0;i<6;i++) snprintf(mac+2*i,3,"%02X",(unsigned)w.mac[i]);
                sqlite3_int64 number=typed(body,size);
                rc=number ? guest_join(db,number,mac,w.day) : MISSING;
                if (rc==MISSING) attempts_wrong(w.mac,now);
                if (rc==MISSING) view=GUEST_WRONG;
                else if (rc==DEVICE_LIMIT) view=GUEST_FULL;
                else if (!rc) result=303;
            }
        }
        if (sqlite3_close(db)) abort();
    }
    close(guard);
    return view ? show(c,GUEST,view,NULL,W_NONE) : result;
}

/* One field of a form as text. Empty when it is missing, broken or too long. */
static void entry(const char *body,size_t size,const char *name,char *out,size_t most)
{
    size_t skip=strlen(name),n=0,i=0;
    *out=0;
    while (i<size && !(size-i>skip && !memcmp(body+i,name,skip) && body[i+skip]=='=')) {
        while (i<size && body[i]!='&') i++;
        i++;
    }
    for (i+=skip+1;i<size && body[i]!='&';i++) {
        char ch=body[i]=='+' ? ' ' : body[i];
        if (ch=='%') {
            char hex[]={i+1<size ? body[i+1] : 0,i+2<size ? body[i+2] : 0,0};
            if (strspn(hex,"0123456789abcdefABCDEF")!=2) { *out=0; return; }
            ch=(char)strtol(hex,NULL,16);
            i+=2;
        }
        if (!ch || n+1>=most) { *out=0; return; }
        if (ch==' ' && !n) continue;
        out[n++]=ch;
        out[n]=0;
    }
    while (n && out[n-1]==' ') out[--n]=0;
}

/* The digits in what a person typed: Bengali ones too, without the signs that
 * belong to an amount or a phone number. Empty for anything else. */
static void digits(const char *in,char *out,size_t most)
{
    size_t n=0;
    const unsigned char *s=(const unsigned char *)in;
    for (*out=0;*s;s++) {
        char ch=(char)*s;
        if (strchr(" ,-+",ch)) continue;
        if (!strncmp((const char *)s,"৳",3)) { s+=2; continue; }
        if (s[0]==0xe0 && s[1]==0xa7 && s[2]>=0xa6 && s[2]<=0xaf) { ch=(char)('0'+s[2]-0xa6); s+=2; }
        if (ch<'0' || ch>'9' || n+1>=most) { *out=0; return; }
        out[n++]=ch;
        out[n]=0;
    }
}

/* Letters and digits only, in capitals. A reference that cannot be one is left
 * out, because the form does not ask for it as a must. */
static void transaction(const char *in,char out[CLAIM_TX+1])
{
    size_t n=0;
    for (;*in;in++) {
        char ch=*in>='a' && *in<='z' ? (char)(*in-32) : *in;
        if (ch==' ' || ch=='-' || ch=='#') continue;
        if (n==CLAIM_TX || !((ch>='0' && ch<='9') || (ch>='A' && ch<='Z'))) { n=0; break; }
        out[n++]=ch;
    }
    out[n>=5 ? n : 0]=0;
}

/* "I have sent the money". It is written down for the owner and opens nothing. */
static int tell(Client *c,const char *body,size_t size)
{
    Typed typed={0};
    char amount[32],last[32];
    Claim claim={.state=CLAIM_WAITS};
    entry(body,size,"name",typed.name,sizeof typed.name);
    entry(body,size,"amount",typed.amount,sizeof typed.amount);
    entry(body,size,"last",typed.last,sizeof typed.last);
    char way[16];
    entry(body,size,"way",way,sizeof way);
    entry(body,size,"tx",typed.tx,sizeof typed.tx);
    if (*way>='1' && *way<='5' && !way[1]) typed.method=claim.method=*way-'0';
    transaction(typed.tx,claim.tx);
    if (!panel_text(typed.tx,sizeof typed.tx,32)) *typed.tx=0;
    digits(typed.amount,amount,sizeof amount);
    digits(typed.last,last,sizeof last);
    bool named=*typed.name && panel_text(typed.name,sizeof typed.name,CLAIM_LETTERS);
    if (!named) *typed.name=0;
    if (!panel_text(typed.amount,sizeof typed.amount,31)) *typed.amount=0;
    if (!panel_text(typed.last,sizeof typed.last,31)) *typed.last=0;
    claim.amount=strtoll(amount,NULL,10);
    enum Word why=!named ? W_NO_NAME : claim.amount<1 || claim.amount>CLAIM_MOST ? W_NO_AMOUNT :
        strlen(last)<4 ? W_NO_LAST : W_NONE;
    if (why) return show(c,PAID,GUEST_NONE,&typed,why);
    memcpy(claim.name,typed.name,sizeof claim.name);
    memcpy(claim.last,last+strlen(last)-4,5);
    struct stat id;
    if (!private_store(&id)) return 503;
    int guard=store_guard(300);
    if (guard<0) return 503;
    int result=503;
    sqlite3 *db=store(false,&id);
    if (db) {
        Witness w;
        Station station;
        Notice notice;
        PortalSettings settings;
        PortalPrefs prefs;
        PayQr qr;
        char scratch[PORTAL_MAX+1];
        enum Seen seen=witness(c->peer,&w);
        int rc=seen==KNOWN ? portal_resolve(db,&w.leases,w.now,c->peer,w.mac,&station) : MISSING;
        if (seen!=KNOWN) result=seen==STRANGER ? 403 : 503;
        else if (rc==MISSING) result=303;
        else if (!rc) rc=portal_display(db,&station,w.day,&notice,&settings);
        if (seen==KNOWN && !rc) {
            prefs.qr=NULL;
            /* Anything but a bill with a code: the next page says what is so. */
            if (notice.access!=ALLOW_GRACE && notice.access!=NOTICE_ONLY) result=303;
            else if (portal_decode(settings.data,scratch,&prefs) && payqr_read(&qr)) {
                prefs.qr=&qr;
                claim.owner=station.owner;
                claim.revision=(int64_t)notice.revision;
                claim.at=(int64_t)w.now;
                claim.day=w.day;
                rc=portal_pays(&prefs,notice.access) ? claim_add(&claim) : EXISTS;
                if (rc!=DB_ERROR && rc!=BAD_INPUT) result=303;
            }
        }
        if (sqlite3_close(db)) abort();
    }
    close(guard);
    return result;
}

/* A picture or font from the list in look.h. It is the same for everybody, so
 * nobody is looked up, and it says nothing to the rules about the reminder. */
static int picture(Client *c,int which)
{
    char name[sizeof LOOK+32];
    struct stat st;
    snprintf(name,sizeof name,LOOK "%s",look_files[which].path+5);
    int fd=open(name,O_RDONLY|O_CLOEXEC|O_NOFOLLOW);
    if (fd<0) return 404;
    FILE *f=!fstat(fd,&st) && S_ISREG(st.st_mode) && st.st_size>0 ? open_memstream(&c->out,&c->size) : NULL;
    if (!f) { close(fd); return 503; }
    fprintf(f,"HTTP/1.1 200 OK\r\nContent-Type: %s\r\nContent-Length: %lld\r\nConnection: close\r\n" LOOK_KEEP
        "X-Content-Type-Options: nosniff\r\n\r\n",look_files[which].type,(long long)st.st_size);
    if (fclose(f)) {
        free(c->out);
        c->out=NULL;
        c->size=0;
        close(fd);
        return 503;
    }
    c->file=fd;
    c->rest=(size_t)st.st_size;
    c->state=SENDING;
    return 0;
}

static void answer(Client *c,int status,const Ask *ask)
{
    if (status==200 && ask->route==PICTURE) {
        if ((status=picture(c,ask->file))) plainly(c,status);
        return;
    }
    if (status==200) {
        const char *body=c->in+c->used-ask->body;
        status=ask->route==ACK ? acknowledge(c,body) : ask->route==JOIN ? join(c,body,ask->body) :
            ask->route==TELL ? tell(c,body,ask->body) : show(c,ask->route,GUEST_NONE,NULL,W_NONE);
    }
    if (status==303) finish(c,303,"See Other","",0,0,ask->route==JOIN ? "/welcome" : ask->route==TELL ? "/sent" : "/done");
    else if (ask->check && settled(c,ask)) return;
    else if (ask->site && !ask->check && online(c->peer)) onward(c,ask);
    /* Some devices and routers check with HEAD or unusual headers. Without
     * internet every request for another site leads to the notice page. */
    else if (status==302 || (status==400 && ask->site)) finish(c,302,"Found","",0,0,"/");
    else if (status) plainly(c,status);
}

static void drop(Client *c)
{
    close(c->fd);
    if (c->rest) close(c->file);
    free(c->out);
    memset(c,0,sizeof *c);
    c->fd=-1;
}

static void receive(Client *c)
{
    size_t room=sizeof c->in-1-c->used;
    ssize_t n=recv(c->fd,c->in+c->used,room,0);
    if (n<0 && (errno==EAGAIN || errno==EINTR)) return;
    if (n<=0) { drop(c); return; }
    c->used+=(size_t)n;
    /* http_head edits a complete head. Work on a copy until the body is in. */
    char copy[sizeof c->in];
    memcpy(copy,c->in,c->used);
    Ask ask;
    int status=http_head(copy,c->used,portal.host,&ask);
    if (!status || (status==200 && c->used<ask.head+ask.body)) return;
    answer(c,status,&ask);
}

static void transmit(Client *c)
{
    ssize_t n=c->size>c->sent ? send(c->fd,c->out+c->sent,c->size-c->sent,MSG_NOSIGNAL) : 0;
    if (n<0 && (errno==EAGAIN || errno==EINTR)) return;
    if (n<0) { drop(c); return; }
    c->sent+=(size_t)n;
    if (c->sent<c->size) return;
    if (c->rest) {
        ssize_t part=sendfile(c->fd,c->file,NULL,c->rest);
        if (part<0 && (errno==EAGAIN || errno==EINTR)) return;
        if (part<=0) { drop(c); return; }
        c->rest-=(size_t)part;
        if (c->rest) return;
        close(c->file);
    }
    free(c->out);
    c->out=NULL;
    /* Wait briefly for the peer to close so unread input cannot reset it. */
    if (!c->size || shutdown(c->fd,SHUT_WR)) drop(c);
    else c->state=CLOSING;
}

static void discard(Client *c)
{
    char junk[1024];
    ssize_t n=recv(c->fd,junk,sizeof junk,0);
    if (!n || (n<0 && errno!=EAGAIN && errno!=EINTR)) drop(c);
}

static int held(uint32_t peer)
{
    int count=0;
    for (Client *c=clients;c<clients+CLIENTS;c++) count+=c->fd>=0 && c->peer==peer;
    return count;
}

/* Phones open connections in advance and may never use them. The oldest of
 * those makes room for its own device, or for one that holds at least two
 * fewer. So nobody loses the only connection to another device. */
static Client *unused(uint32_t peer,bool own)
{
    Client *oldest=NULL;
    int count=held(peer);
    for (Client *c=clients;c<clients+CLIENTS;c++) {
        if (c->fd<0 || c->state!=READING || c->used || (oldest && c->opened>=oldest->opened)) continue;
        if (c->peer==peer || (!own && held(c->peer)>count+1)) oldest=c;
    }
    return oldest;
}

static void admit(int64_t now)
{
    struct sockaddr_in from={0};
    socklen_t size=sizeof from;
    int fd=accept4(portal.listener,(struct sockaddr *)&from,&size,SOCK_CLOEXEC|SOCK_NONBLOCK);
    if (fd<0) return;
    uint32_t peer=ntohl(from.sin_addr.s_addr);
    Client *free_slot=NULL;
    bool full=held(peer)>=PER_PEER;
    for (Client *c=clients;c<clients+CLIENTS && !full;c++) if (c->fd<0) free_slot=c;
    if (size!=sizeof from || from.sin_family!=AF_INET || peer==portal.ip ||
        (!free_slot && !(free_slot=unused(peer,full)))) {
        /* The next try goes to the internet, if the device has it. */
        sign(&(Client){.fd=fd},SIGN_WAVE);
        close(fd);
        return;
    }
    if (free_slot->fd>=0) drop(free_slot);
    unsigned char first[64];
    socklen_t length=sizeof first;
    free_slot->behind=!getsockopt(fd,IPPROTO_TCP,TCP_SAVED_SYN,first,&length) && length>=20 &&
        first[0]>>4==4 && gate_behind(first[8]);
    free_slot->fd=fd;
    free_slot->peer=peer;
    free_slot->opened=now;
}

/* The device can be recreated by a network reload. Follow it only by opening
 * a fresh socket, which repeats every address and interface check. */
static void attach(void)
{
    unsigned index=if_nametoindex(portal.interface);
    if (portal.listener>=0 && index==portal.index) return;
    if (portal.listener>=0) {
        close(portal.listener);
        portal.listener=-1;
        for (Client *c=clients;c<clients+CLIENTS;c++) if (c->fd>=0) drop(c);
        memset(pages,0,sizeof pages);
        crowd_forget();
    }
    if (!index) return;
    int fd=management_socket(portal.interface,portal.other,portal.address,portal.port);
    if (fd>=0 && !setsockopt(fd,IPPROTO_TCP,TCP_SAVE_SYN,&(int){1},sizeof(int)) && !listen(fd,16) && if_nametoindex(portal.interface)==index) {
        portal.index=index;
        portal.listener=fd;
    } else if (fd>=0) close(fd);
}

static int run(void)
{
    int64_t checked=ticks();
    while (!stopping) {
        struct pollfd p[CLIENTS+1];
        int64_t now=ticks();
        int wait=2000,busy=0;
        for (int i=0;i<CLIENTS;i++) {
            Client *c=clients+i;
            p[i]=(struct pollfd){.fd=c->fd,.events=c->state==SENDING ? POLLOUT : POLLIN};
            if (c->fd<0) continue;
            busy++;
            int64_t left=c->opened+(c->state==READING ? REQUEST_MS : TOTAL_MS)-now;
            if (left<wait) wait=left>0 ? (int)left : 0;
        }
        /* Without room for a new device, which holds none like the router
         * itself, everybody waits in the queue of the listener. */
        p[CLIENTS]=(struct pollfd){.fd=busy<CLIENTS || unused(portal.ip,false) ? portal.listener : -1,.events=POLLIN};
        if (poll(p,CLIENTS+1,wait)<0) {
            if (errno==EINTR) continue;
            return 1;
        }
        now=ticks();
        for (int i=0;i<CLIENTS;i++) {
            Client *c=clients+i;
            if (c->fd<0) continue;
            if (now-c->opened>=(c->state==READING ? REQUEST_MS : TOTAL_MS)) {
                /* Not a web request, perhaps of an app that waits for its server to begin. */
                if (c->state==READING) sign(c,SIGN_WAVE);
                drop(c);
            }
            else if (!p[i].revents) continue;
            else if (c->state==READING) receive(c);
            else if (c->state==SENDING) transmit(c);
            else discard(c);
        }
        if (p[CLIENTS].revents) admit(now);
        if (now-checked>=2000) {
            attach();
            checked=now;
        }
    }
    return 0;
}

int main(int argc,char **argv)
{
    if (argc!=7 || !geteuid() || !getegid() || !getuid() || !getgid()) return 1;
    portal.interface=argv[1];
    portal.other=argv[2];
    portal.address=argv[3];
    portal.leases=argv[5];
    portal.state=argv[6];
    struct in_addr ip;
    size_t digits=strspn(argv[4],"0123456789");
    portal.port=digits==strlen(argv[4]) && digits<6 ? atoi(argv[4]) : 0;
    if (inet_pton(AF_INET,argv[3],&ip)!=1 || portal.port<1024 || portal.port>65535 ||
        !strcmp(argv[1],"lo") || !strcmp(argv[2],"lo") || !strcmp(argv[1],argv[2]) ||
        portal.leases[0]!='/' || portal.state[0]!='/') return 1;
    portal.ip=ntohl(ip.s_addr);
    char canonical[INET_ADDRSTRLEN];
    if (!inet_ntop(AF_INET,&ip,canonical,sizeof canonical)) return 1;
    snprintf(portal.host,sizeof portal.host,"%s:%d",canonical,portal.port);
    struct stat st;
    struct sigaction sa={.sa_handler=stop};
    sigemptyset(&sa.sa_mask);
    signal(SIGPIPE,SIG_IGN); /* sendfile has no flag for a browser that left. */
    umask(0077);
    if (prctl(PR_SET_NO_NEW_PRIVS,1,0,0,0) || prctl(PR_SET_DUMPABLE,0,0,0,0) ||
        setrlimit(RLIMIT_CORE,&(struct rlimit){0}) || !private_store(&st) ||
        sigaction(SIGTERM,&sa,NULL) || sigaction(SIGINT,&sa,NULL)) return 1;
    for (int i=0;i<CLIENTS;i++) clients[i].fd=-1;
    portal.listener=-1;
    attach();
    if (portal.listener<0) return 1;
    int rc=run();
    for (Client *c=clients;c<clients+CLIENTS;c++) if (c->fd>=0) drop(c);
    if (portal.listener>=0) close(portal.listener);
    return rc;
}
