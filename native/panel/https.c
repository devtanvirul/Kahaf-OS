/* Single-origin HTTP/1.1 over TLS. One child per connection, one bounded
 * request at a time. A browser may ask again on the same connection: over a
 * phone line each new one costs three round trips before the first answer.
 * Optional one-shot enrollment runs separately from the normal read UI. */
#define _GNU_SOURCE
#include "panel.h"
#include "management.h"
#include "refuse.h"
#include "look.h"
#include "enroll.h"
#include <sys/mman.h>
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <net/if.h>
#include <openssl/evp.h>
#include <openssl/ssl.h>
#include <openssl/x509v3.h>
#include <netinet/tcp.h>
#include <signal.h>
#include <poll.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#ifndef ASSETS
#define ASSETS "/usr/share/kahaf/panel/"
#endif
#ifndef TLS_DIR
#define TLS_DIR "/etc/kahaf/tls/"
#endif
/* The second listener for the owner's own private tunnel. It has its own address
 * and with it its own certificate. */
#ifndef REMOTE_TLS_DIR
#define REMOTE_TLS_DIR "/etc/kahaf/remote/tls/"
#endif
/* The certificate of the owner's own authority, for the owner's devices. It is
 * public, its key never comes here. */
#ifndef AUTHORITY_FILE
#define AUTHORITY_FILE "/etc/kahaf/ca/server.crt"
#endif
#define AUTHORITY_LINE "GET /kahaf-ca.crt HTTP/1.1"
#define PORT 8443
#define SESSIONS 8           /* Browsers open spare connections, and each holds a place. */
#define PATIENCE 12          /* Seconds for a request, and for each step of a file. */
#define FILE_PATIENCE 90     /* Seconds for a whole file on a slow link. */
#ifndef IDLE
#define IDLE 20              /* Seconds that a connection may wait for its next request. */
#endif
#define REQUESTS 1000        /* Then the browser opens a new one. */
#define LAST "Connection: close\r\n"
#define NEXT "Connection: keep-alive\r\n"

static int64_t ticks(void);
static struct { const char *own,*other,*ip; int port,fd; unsigned index; } panel;
static pid_t sessions[SESSIONS];

/* Shared with the children. A place is 0 while its child works and the time
 * since when it waits for a next request. When a new connection finds no place,
 * the longest waiting child has to go. Only the side that changes the number
 * first may act on it, so no child ends after it has begun to read a request. */
static struct { _Atomic int64_t idle[SESSIONS]; atomic_int wanted; } *places;
enum { LEAVE=-1 };

static void reject(SSL *tls)
{
    const char msg[]="HTTP/1.1 400 Bad Request\r\n" SECURITY LAST "Content-Length: 0\r\n\r\n";
    SSL_write(tls,msg,sizeof msg-1);
}

/* A file of the package, the same for everybody. The package only holds packed
 * copies, which every browser takes over HTTPS. A plain file beside one goes to
 * those who do not ask for gzip. A slow link may take its time as long as it moves:
 * half a script leaves a page that does nothing. The length lets the browser
 * notice a file that was cut off all the same.
 * known is NULL for a file that no browser may keep. For the others it is the mark
 * the browser sent with If-None-Match, or empty. A browser keeps scripts and
 * styles, but asks each time, and the mark is made of the content. So after an
 * upgrade nobody sees an old script, and otherwise nothing is sent again. */
static int mark(FILE *file,char out[37])
{
    unsigned char buf[4096],hash[EVP_MAX_MD_SIZE];
    size_t len;
    EVP_MD_CTX *md=EVP_MD_CTX_new();
    int ok=md && EVP_DigestInit_ex(md,EVP_sha256(),NULL)==1;
    while (ok && (len=fread(buf,1,sizeof buf,file))) ok=EVP_DigestUpdate(md,buf,len)==1;
    ok=ok && !ferror(file) && EVP_DigestFinal_ex(md,hash,NULL)==1;
    EVP_MD_CTX_free(md);
    rewind(file);
    if (!ok) return 0;
    char *s=out;
    *s++='"';
    for (int i=0;i<16;i++) s+=snprintf(s,3,"%02x",hash[i]);
    *s++='"';
    *s=0;
    return 1;
}

/* 1 if the whole answer is out and the connection can go on. Pictures and
 * fonts are packed already and never change under their name (look.h). */
static int asset(SSL *tls,const char *path,const char *type,int packed,const char *known,const char *link)
{
    char buf[4096];
    int whole=0;
    FILE *file=NULL;
    struct stat st;
    if (!packed && !(file=fopen(path,"rb"))) packed=1;
    if (packed) {
        int n=snprintf(buf,sizeof buf,"%s.gz",path);
        if (n>0 && (size_t)n<sizeof buf) file=fopen(buf,"rb");
        if (!file) {
            packed=0;
            file=fopen(path,"rb");
        }
    }
    if (!file) { reject(tls); return 0; }
    if (fstat(fileno(file),&st)) { fclose(file); reject(tls); return 0; }
    const int text=strncmp(type,"image/",6) && strncmp(type,"font/",5);
    char tag[37],keep[96]="Cache-Control: no-store\r\n";
    if (!text) snprintf(keep,sizeof keep,LOOK_KEEP);
    else if (known && mark(file,tag)) {
        snprintf(keep,sizeof keep,"Cache-Control: private, no-cache\r\nETag: %s\r\n",tag);
        if (!strcmp(known,tag)) {
            int n=snprintf(buf,sizeof buf,"HTTP/1.1 304 Not Modified\r\n" GUARDS "%s%s\r\n",link,keep);
            whole=SSL_write(tls,buf,n)==n;
            fclose(file);
            return whole;
        }
    }
    int n=snprintf(buf,sizeof buf,"HTTP/1.1 200 OK\r\n" GUARDS "%s%s"
                   "Content-Type: %s%s\r\n%sContent-Length: %lld\r\n\r\n",
                   link,keep,type,strncmp(type,"text/",5)?"":"; charset=utf-8",packed?"Content-Encoding: gzip\r\n":"",(long long)st.st_size);
    const int64_t end=ticks()+FILE_PATIENCE*1000;
    if (SSL_write(tls,buf,n)==n) {
        size_t len;
        long long sent=0;
        while ((len=fread(buf,1,sizeof buf,file))) {
            int64_t left=(end-ticks()+999)/1000;
            if (left<=0) break;
            alarm(left<PATIENCE?(unsigned)left:PATIENCE);
            if (SSL_write(tls,buf,len)!=(int)len) break;
            sent+=(long long)len;
        }
        whole=sent==(long long)st.st_size;
    }
    fclose(file);
    return whole;
}

/* Browsers send a plain list. Anything unusual gets the plain file. */
static int unpacks(const char *list)
{
    for (const char *s=list;s && *s;) {
        s+=strspn(s," ,");
        size_t n=strcspn(s,",");
        if (n==4 && !strncasecmp(s,"gzip",4)) return 1;
        s+=n;
    }
    return 0;
}

struct request {
    char *claim, *line, *host, *origin, *length, *type, *cookie, *csrf, *site, *mode, *dest, *packing, *known, *link;
};

/* Split only CRLF lines. Reject folded fields, duplicates (even with
 * different casing), unsupported framing and alternate routing metadata. */
static int parse(char *s,struct request *r)
{
    char *end=strstr(s,"\r\n");
    if (!end) return 0;
    *end=0;
    r->line=s;
    char *names[48];
    size_t count=0;
    for (s=end+2; *s; s=end+2) {
        end=strstr(s,"\r\n");
        if (!end || count>=48) return 0;
        *end=0;
        char *colon=strchr(s,':');
        if (!colon || colon==s) return 0;
        *colon=0;
        if (strspn(s,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-")!=strlen(s))
            return 0;
        for (size_t i=0;i<count;i++) if (!strcasecmp(names[i],s)) return 0;
        names[count++]=s;
        char *v=colon+1;
        while (*v==' ') v++;
        if (!strcasecmp(s,"X-Kahaf-Code")) r->claim=v;
        else if (!strcasecmp(s,"Host")) r->host=v;
        else if (!strcasecmp(s,"Origin")) r->origin=v;
        else if (!strcasecmp(s,"Content-Length")) r->length=v;
        else if (!strcasecmp(s,"Content-Type")) r->type=v;
        else if (!strcasecmp(s,"Accept-Encoding")) r->packing=v;
        else if (!strcasecmp(s,"If-None-Match")) r->known=v;
        else if (!strcasecmp(s,"Cookie")) r->cookie=v;
        else if (!strcasecmp(s,"X-Kahaf-CSRF")) r->csrf=v;
        else if (!strcasecmp(s,"Connection")) r->link=v;
#ifdef PANEL_REPORTS
        else if (!strcasecmp(s,"Sec-Fetch-Site")) r->site=v;
        else if (!strcasecmp(s,"Sec-Fetch-Mode")) r->mode=v;
        else if (!strcasecmp(s,"Sec-Fetch-Dest")) r->dest=v;
#endif
        else if (!strcasecmp(s,"Transfer-Encoding") || !strcasecmp(s,"Upgrade") ||
                 !strcasecmp(s,"Expect") || !strcasecmp(s,"Content-Encoding") ||
                 !strcasecmp(s,"Forwarded") || !strncasecmp(s,"X-Forwarded-",12)) return 0;
    }
    return 1;
}

#ifdef PANEL_BILLING
/* The only large body. It goes straight into a file, piece by piece, and only
 * after the writer allowed it. A link that stands still ends it, a slow one
 * does not. An incomplete file is removed. */
static void upload(SSL *tls,const struct request *r,const char *first,size_t have)
{
    if (!r->length || strlen(r->length)>8 || !strlen(r->length) || strspn(r->length,"0123456789")!=strlen(r->length)) { reject(tls); return; }
    size_t left=(size_t)atol(r->length);
    int fd=left && left<=FIRMWARE_LIMIT && have<=left ? panel_upload(r->cookie,r->csrf) : -1;
    if (fd<0) { reject(tls); return; }
    char buf[16384];
    /* An alarm would leave the file behind, so the socket itself gives up. */
    struct timeval patience={.tv_sec=PATIENCE};
    int ok=!setsockopt(SSL_get_fd(tls),SOL_SOCKET,SO_RCVTIMEO,&patience,sizeof patience) &&
        write(fd,first,have)==(ssize_t)have;
    alarm(0);
    left-=have;
    const int64_t end=ticks()+1500*1000;
    while (ok && left) {
        int got=SSL_read(tls,buf,left<sizeof buf ? (int)left : (int)sizeof buf);
        if (got<=0 || ticks()>=end || write(fd,buf,(size_t)got)!=got) ok=0;
        else left-=(size_t)got;
    }
    if (close(fd)) ok=0;
    alarm(PATIENCE);
    if (!ok) { panel_upload_drop(); reject(tls); return; }
    const char msg[]="HTTP/1.1 200 OK\r\n" SECURITY LAST "Content-Type: application/json\r\nContent-Length: 2\r\n\r\n{}";
    SSL_write(tls,msg,sizeof msg-1);
}
#endif

/* The answer of the worker in one piece, so that no part of it waits for the
 * browser to confirm an earlier one. 1 if all of it is out. */
static int answer(SSL *tls,const char *reply,size_t size,const char *link)
{
    const char *body=strstr(reply,"\r\n\r\n");
    char *out=NULL;
    size_t length=0;
    FILE *all=body ? open_memstream(&out,&length) : NULL;
    if (!all) return 0;
    body+=4;
    size_t head=(size_t)(body-reply);
    fwrite(reply,1,head-2,all);
    fprintf(all,"%sContent-Length: %zu\r\n\r\n",link,size-head);
    fwrite(body,1,size-head,all);
    int ok=!fclose(all) && SSL_write(tls,out,(int)length)==(int)length;
    free(out);
    return ok;
}

/* One request. 1 if the browser may send the next one on this connection. That
 * needs a browser which asks for it and an answer that went out whole.
 * Everything unusual ends the connection. */
static int serve(SSL *tls,const char *origin,Enrollment *gate,int more)
{
#ifdef PANEL_BILLING
    char buf[8192+TRANSFER_LIMIT+1];
#else
    char buf[8192+BODY_LIMIT+1];
#endif
    size_t n=0, head=0;
    while (!head && n<8192) {
        int got=SSL_read(tls,buf+n,8192-n);
        if (got<=0) return 0;
        n+=got;
        buf[n]=0;
        char *split=strstr(buf,"\r\n\r\n");
        if (split) head=(size_t)(split-buf)+4;
    }
    if (!head) { reject(tls); return 0; }
    for (size_t i=0;i<head;i++) {
        if (buf[i]=='\r' && i+1<head && buf[i+1]=='\n') { i++; continue; }
        if (buf[i]<' ' || (unsigned char)buf[i]>126) { reject(tls); return 0; }
    }
    buf[head-2]=0;
    struct request r={.claim="",.cookie="",.csrf="",.known=""};
    if (!parse(buf,&r)) { reject(tls); return 0; }
    int trusted=r.host && !strcmp(r.host,origin+8) &&
                (!r.origin || !strcmp(r.origin,origin));
#ifdef PANEL_REPORTS
    /* Handle site denial like Origin so a separate POST body record is drained. */
    if (r.site && strcmp(r.site,"same-origin") && strcmp(r.site,"none")) {
        /* The owner may follow a link, such as the two in LuCI. That opens the
         * page in a tab of its own, or saves the public file for a device. Both
         * are the same for everybody and hold no data. No other file and no
         * action can be reached this way. */
        int visit=(!strcmp(r.line,"GET / HTTP/1.1") || !strcmp(r.line,AUTHORITY_LINE)) && r.mode && !strcmp(r.mode,"navigate") &&
                  r.dest && !strcmp(r.dest,"document");
        if (!visit) trusted=0;
    }
#endif
    const int stay=more && !gate && r.link && !strcasecmp(r.link,"keep-alive");
    const char *link=stay ? NEXT : LAST;
    if (!strncmp(r.line,"GET ",4)) {
        if (!trusted || r.length || head!=n) { reject(tls); return 0; }
        int packed=unpacks(r.packing);
        if (!strcmp(r.line,"GET / HTTP/1.1")) return asset(tls,gate?ASSETS "enroll.html":ASSETS "index.html","text/html",packed,NULL,link) && stay;
        if (!strcmp(r.line,"GET /app.js HTTP/1.1")) return asset(tls,gate?ASSETS "enroll.js":ASSETS "app.js","text/javascript",packed,r.known,link) && stay;
        if (!strcmp(r.line,"GET /style.css HTTP/1.1")) return asset(tls,ASSETS "style.css","text/css",packed,r.known,link) && stay;
        if (!gate && !strcmp(r.line,"GET /theme.js HTTP/1.1")) return asset(tls,ASSETS "theme.js","text/javascript",packed,r.known,link) && stay;
        const size_t path=strcspn(r.line+4," ");
        for (int i=0;i<LOOKS;i++) {
            if (strlen(look_files[i].path)!=path || strncmp(r.line+4,look_files[i].path,path) || strcmp(r.line+4+path," HTTP/1.1")) continue;
            char name[sizeof LOOK+32];
            snprintf(name,sizeof name,LOOK "%s",look_files[i].path+5);
            return asset(tls,name,look_files[i].type,0,NULL,link) && stay;
        }
        if (!gate && !strcmp(r.line,AUTHORITY_LINE)) return asset(tls,AUTHORITY_FILE,"application/x-x509-ca-cert",0,NULL,link) && stay;
        if (gate && !strcmp(r.line,"GET /mode HTTP/1.1")) {
            const char *mode=gate->recovery?"recover":"setup";
            const char hdr[]="HTTP/1.1 200 OK\r\n" SECURITY LAST "Content-Type: text/plain\r\n\r\n";
            if (SSL_write(tls,hdr,sizeof hdr-1)==sizeof hdr-1) SSL_write(tls,mode,strlen(mode));
            return 0;
        }
        reject(tls);
        return 0;
    }
#ifdef PANEL_BILLING
    if (!gate && !strcmp(r.line,"POST /api/firmware-file HTTP/1.1")) {
        if (trusted && r.origin && r.type && !strcmp(r.type,"application/octet-stream")) upload(tls,&r,buf+head,n-head);
        else reject(tls);
        return 0;
    }
#endif
    size_t limit=BODY_LIMIT;
#ifdef PANEL_BILLING
    if (!strncmp(r.line,"POST /api/backup-",17) || !strncmp(r.line,"POST /api/record-",17) ||
        !strcmp(r.line,"POST /api/firmware HTTP/1.1")) limit=TRANSFER_LIMIT;
#endif
    if (!r.length || !*r.length || *r.length=='0' || strlen(r.length)>(limit>999 ? 4 : 3) ||
        strspn(r.length,"0123456789")!=strlen(r.length)) { reject(tls); return 0; }
    size_t len=atoi(r.length);
    if (len>limit || n>head+len) { reject(tls); return 0; }
    /* Consume a bounded, unambiguous body before replying. Closing while
     * a separate TLS record is unread can reset the connection on denial. */
    while (n<head+len) {
        int got=SSL_read(tls,buf+n,head+len-n);
        if (got<=0) return 0;
        n+=got;
    }
    if (!trusted || !r.origin || !r.type || strcmp(r.type,"application/octet-stream")) {
        reject(tls);
        return 0;
    }
#ifdef PANEL_MODE_LAB
    const char *routes[]={"/api/login","/api/logout","/api/mode","/api/change"};
    const char *route=NULL;
#else
    const char *routes[]={"/api/login","/api/logout","/api/customers","/api/devices"};
    const char *route=NULL;
#ifdef PANEL_REPORTS
#ifdef PANEL_PAYMENTS
    if (!strcmp(r.line,"POST /api/ledger-copy HTTP/1.1")) route="/api/ledger-copy";
    if (!strcmp(r.line,"POST /api/ledger-review HTTP/1.1")) route="/api/ledger-review";
    if (!strcmp(r.line,"POST /api/ledger-extra HTTP/1.1")) route="/api/ledger-extra";
    if (!strcmp(r.line,"POST /api/ledger-cancel HTTP/1.1")) route="/api/ledger-cancel";
#ifdef PANEL_BILLING
    if (!strcmp(r.line,"POST /api/ledger-restore HTTP/1.1")) route="/api/ledger-restore";
    if (!strcmp(r.line,"POST /api/ledger-list HTTP/1.1")) route="/api/ledger-list";
    if (!strcmp(r.line,"POST /api/ledger-delete HTTP/1.1")) route="/api/ledger-delete";
    if (!strcmp(r.line,"POST /api/backup-export HTTP/1.1")) route="/api/backup-export";
    if (!strcmp(r.line,"POST /api/backup-read HTTP/1.1")) route="/api/backup-read";
    if (!strcmp(r.line,"POST /api/backup-import HTTP/1.1")) route="/api/backup-import";
    if (!strcmp(r.line,"POST /api/backup-write HTTP/1.1")) route="/api/backup-write";
    if (!strcmp(r.line,"POST /api/backup-cancel HTTP/1.1")) route="/api/backup-cancel";
    if (!strcmp(r.line,"POST /api/clock HTTP/1.1")) route="/api/clock";
    if (!strcmp(r.line,"POST /api/firmware HTTP/1.1")) route="/api/firmware";
    if (!strcmp(r.line,"POST /api/record-pick HTTP/1.1")) route="/api/record-pick";
    if (!strcmp(r.line,"POST /api/record-until HTTP/1.1")) route="/api/record-until";
    if (!strcmp(r.line,"POST /api/record-customer HTTP/1.1")) route="/api/record-customer";
    if (!strcmp(r.line,"POST /api/record-delete HTTP/1.1")) route="/api/record-delete";
    if (!strcmp(r.line,"POST /api/record-usage HTTP/1.1")) route="/api/record-usage";
    if (!strcmp(r.line,"POST /api/record-usage-delete HTTP/1.1")) route="/api/record-usage-delete";
    if (!strcmp(r.line,"POST /api/usage HTTP/1.1")) route="/api/usage";
    if (!strcmp(r.line,"POST /api/usage-status HTTP/1.1")) route="/api/usage-status";
    if (!strcmp(r.line,"POST /api/dues-pages HTTP/1.1")) route="/api/dues-pages";
    if (!strcmp(r.line,"POST /api/device-totals HTTP/1.1")) route="/api/device-totals";
    if (!strcmp(r.line,"POST /api/drive-state HTTP/1.1")) route="/api/drive-state";
    if (!strcmp(r.line,"POST /api/usage-chart HTTP/1.1")) route="/api/usage-chart";
    if (!strcmp(r.line,"POST /api/customer-rows HTTP/1.1")) route="/api/customer-rows";
    if (!strcmp(r.line,"POST /api/access-status HTTP/1.1")) route="/api/access-status";
    if (!strcmp(r.line,"POST /api/nearby HTTP/1.1")) route="/api/nearby";
    if (!strcmp(r.line,"POST /api/nearby-other HTTP/1.1")) route="/api/nearby-other";
    if (!strcmp(r.line,"POST /api/seen HTTP/1.1")) route="/api/seen";
    if (!strcmp(r.line,"POST /api/check HTTP/1.1")) route="/api/check";
    if (!strcmp(r.line,"POST /api/find HTTP/1.1")) route="/api/find";
    if (!strcmp(r.line,"POST /api/names HTTP/1.1")) route="/api/names";
    if (!strcmp(r.line,"POST /api/usage-totals HTTP/1.1")) route="/api/usage-totals";
    if (!strcmp(r.line,"POST /api/usage-hours HTTP/1.1")) route="/api/usage-hours";
    if (!strcmp(r.line,"POST /api/services HTTP/1.1")) route="/api/services";
    if (!strcmp(r.line,"POST /api/service-set HTTP/1.1")) route="/api/service-set";
    if (!strcmp(r.line,"POST /api/wifi HTTP/1.1")) route="/api/wifi";
    if (!strcmp(r.line,"POST /api/dhcp HTTP/1.1")) route="/api/dhcp";
    if (!strcmp(r.line,"POST /api/restart HTTP/1.1")) route="/api/restart";
    if (!strcmp(r.line,"POST /api/preview HTTP/1.1")) route="/api/preview";
    if (!strcmp(r.line,"POST /api/usage-keep HTTP/1.1")) route="/api/usage-keep";
    if (!strcmp(r.line,"POST /api/mode HTTP/1.1")) route="/api/mode";
    if (!strcmp(r.line,"POST /api/uplink HTTP/1.1")) route="/api/uplink";
    if (!strcmp(r.line,"POST /api/radio HTTP/1.1")) route="/api/radio";
    if (!strcmp(r.line,"POST /api/guest HTTP/1.1")) route="/api/guest";
    if (!strcmp(r.line,"POST /api/reach HTTP/1.1")) route="/api/reach";
    if (!strcmp(r.line,"POST /api/foreign HTTP/1.1")) route="/api/foreign";
    if (!strcmp(r.line,"POST /api/line HTTP/1.1")) route="/api/line";
    if (!strcmp(r.line,"POST /api/live HTTP/1.1")) route="/api/live";
    if (!strcmp(r.line,"POST /api/monitor HTTP/1.1")) route="/api/monitor";
    if (!strcmp(r.line,"POST /api/guest-codes HTTP/1.1")) route="/api/guest-codes";
    if (!strcmp(r.line,"POST /api/guest-code HTTP/1.1")) route="/api/guest-code";
    if (!strcmp(r.line,"POST /api/payqr HTTP/1.1")) route="/api/payqr";
    if (!strcmp(r.line,"POST /api/payqr-save HTTP/1.1")) route="/api/payqr-save";
    if (!strcmp(r.line,"POST /api/words HTTP/1.1")) route="/api/words";
    if (!strcmp(r.line,"POST /api/words-save HTTP/1.1")) route="/api/words-save";
    if (!strcmp(r.line,"POST /api/words-page HTTP/1.1")) route="/api/words-page";
    if (!strcmp(r.line,"POST /api/claims HTTP/1.1")) route="/api/claims";
    if (!strcmp(r.line,"POST /api/claim-refuse HTTP/1.1")) route="/api/claim-refuse";
    if (!strcmp(r.line,"POST /api/postpone HTTP/1.1")) route="/api/postpone";
    if (!strcmp(r.line,"POST /api/plan-batch HTTP/1.1")) route="/api/plan-batch";
    if (!strcmp(r.line,"POST /api/last-batch HTTP/1.1")) route="/api/last-batch";
    if (!strcmp(r.line,"POST /api/journal HTTP/1.1")) route="/api/journal";
    if (!strcmp(r.line,"POST /api/sessions HTTP/1.1")) route="/api/sessions";
    if (!strcmp(r.line,"POST /api/statement HTTP/1.1")) route="/api/statement";
    if (!strcmp(r.line,"POST /api/dues HTTP/1.1")) route="/api/dues";
    if (!strcmp(r.line,"POST /api/cards HTTP/1.1")) route="/api/cards";
    if (!strcmp(r.line,"POST /api/text-save HTTP/1.1")) route="/api/text-save";
    if (!strcmp(r.line,"POST /api/conflicts HTTP/1.1")) route="/api/conflicts";
    if (!strcmp(r.line,"POST /api/book HTTP/1.1")) route="/api/book";
    if (!strcmp(r.line,"POST /api/tariff HTTP/1.1")) route="/api/tariff";
    if (!strcmp(r.line,"POST /api/postponed HTTP/1.1")) route="/api/postponed";
    if (!strcmp(r.line,"POST /api/bot HTTP/1.1")) route="/api/bot";
    if (!strcmp(r.line,"POST /api/bot-save HTTP/1.1")) route="/api/bot-save";
    if (!strcmp(r.line,"POST /api/bot-code HTTP/1.1")) route="/api/bot-code";
    if (!strcmp(r.line,"POST /api/bot-drop HTTP/1.1")) route="/api/bot-drop";
    if (!strcmp(r.line,"POST /api/stay HTTP/1.1")) route="/api/stay";
    if (!strcmp(r.line,"POST /api/resume HTTP/1.1")) route="/api/resume";
    if (!strcmp(r.line,"POST /api/watch HTTP/1.1")) route="/api/watch";
    if (!strcmp(r.line,"POST /api/alerts HTTP/1.1")) route="/api/alerts";
#else
    if (!strcmp(r.line,"POST /api/ledger-stage HTTP/1.1")) route="/api/ledger-stage";
#endif
    if (!strcmp(r.line,"POST /api/portal-read HTTP/1.1")) route="/api/portal-read";
    if (!strcmp(r.line,"POST /api/portal-review HTTP/1.1")) route="/api/portal-review";
    if (!strcmp(r.line,"POST /api/portal-confirm HTTP/1.1")) route="/api/portal-confirm";
    if (!strcmp(r.line,"POST /api/customer-review HTTP/1.1")) route="/api/customer-review";
    if (!strcmp(r.line,"POST /api/customer-confirm HTTP/1.1")) route="/api/customer-confirm";
    if (!strcmp(r.line,"POST /api/device-review HTTP/1.1")) route="/api/device-review";
    if (!strcmp(r.line,"POST /api/plan HTTP/1.1")) route="/api/plan";
    if (!strcmp(r.line,"POST /api/plan-review HTTP/1.1")) route="/api/plan-review";
    if (!strcmp(r.line,"POST /api/rates HTTP/1.1")) route="/api/rates";
    if (!strcmp(r.line,"POST /api/rates-review HTTP/1.1")) route="/api/rates-review";
    if (!strcmp(r.line,"POST /api/profile HTTP/1.1")) route="/api/profile";
    if (!strcmp(r.line,"POST /api/note HTTP/1.1")) route="/api/note";
    if (!strcmp(r.line,"POST /api/collection HTTP/1.1")) route="/api/collection";
    if (!strcmp(r.line,"POST /api/review HTTP/1.1")) route="/api/review";
    if (!strcmp(r.line,"POST /api/confirm HTTP/1.1")) route="/api/confirm";
#endif
    if (!strcmp(r.line,"POST /api/quote HTTP/1.1")) route="/api/quote";
    if (!strcmp(r.line,"POST /api/billing HTTP/1.1")) route="/api/billing";
#ifndef PANEL_PAYMENTS
#ifdef PAIR_REVIEW_LAB
    if (!strcmp(r.line,"POST /api/pair-review HTTP/1.1")) route="/api/pair-review";
    if (!strcmp(r.line,"POST /api/pair-check HTTP/1.1")) route="/api/pair-check";
    if (!strcmp(r.line,"POST /api/pair-cancel HTTP/1.1")) route="/api/pair-cancel";
    if (!strcmp(r.line,"POST /api/traffic-preview HTTP/1.1")) route="/api/traffic-preview";
    if (!strcmp(r.line,"POST /api/traffic-check HTTP/1.1")) route="/api/traffic-check";
    if (!strcmp(r.line,"POST /api/traffic-cancel HTTP/1.1")) route="/api/traffic-cancel";
#endif
    if (!strcmp(r.line,"POST /api/usage HTTP/1.1")) route="/api/usage";
#endif
#endif
#endif
#ifdef PANEL_STATUS
    if (!strcmp(r.line,"POST /api/status HTTP/1.1")) route="/api/status";
#endif
    for (size_t i=0;i<4;i++) {
        char line[64];
        snprintf(line,sizeof line,"POST %s HTTP/1.1",routes[i]);
        if (!strcmp(line,r.line)) route=routes[i];
    }
    if (gate) {
        if (strcmp(r.line,gate->recovery?"POST /api/recover HTTP/1.1":
                   "POST /api/setup HTTP/1.1")) { reject(tls); return 0; }
    } else if (!route) { reject(tls); return 0; }
    if (gate) {
        int rc=enrollment_submit(gate,r.claim,buf+head,len);
        OPENSSL_cleanse(buf,sizeof buf);
        char out[1024];
        int bytes=snprintf(out,sizeof out,"HTTP/1.1 %d %s\r\n" SECURITY LAST
            "Content-Type: application/json\r\nContent-Length: 2\r\n\r\n{}",
            rc,rc==201?"Created":rc==403?"Forbidden":rc==410?"Gone":
            rc==409?"Conflict":"Bad Request");
        if (bytes>0 && (size_t)bytes<sizeof out) SSL_write(tls,out,bytes);
        return 0;
    }
    char *response=NULL;
    size_t size=0;
    FILE *stream=open_memstream(&response,&size);
    if (!stream) return 0;
    panel_request(stream,route,r.cookie,r.csrf,buf+head,len);
#ifdef PANEL_BILLING
    /* The largest one holds the balances of 90 accounts. */
    const size_t most=48*1024;
#else
    const size_t most=4096;
#endif
    const int sent=!fclose(stream) && size && size<most && answer(tls,response,size,link);
#ifdef PANEL_BILLING
    /* A body may carry a backup passphrase. */
    OPENSSL_cleanse(buf,sizeof buf);
#endif
    free(response);
    return sent && stay;
}

static int64_t ticks(void)
{
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC,&t)) abort();
    return (int64_t)t.tv_sec*1000+t.tv_nsec/1000000;
}

static const char *reason(int error)
{
    if (!error) return NULL;
    if (!if_nametoindex(panel.own)) return "the own network is not there";
    if (!if_nametoindex(panel.other)) return "the customer network is not there";
    if (error==EADDRNOTAVAIL) return "the address is not on the own network";
    if (error==EADDRINUSE) return "the port is taken";
    return "the own network cannot be used";
}

/* A network reload can create the device again or take its address away. Follow
 * only by opening a fresh socket, which repeats every address and interface
 * check. Loopback stays. Returns 0 or the error. */
static int attach(int enrolling)
{
    unsigned index=if_nametoindex(panel.own);
    if (panel.fd>=0 && (!panel.other || (index==panel.index && management_address(panel.own,panel.ip)))) return 0;
    if (panel.fd>=0) {
        close(panel.fd);
        panel.fd=-1;
        /* Never cut off a password that is being saved. Such a session ends by
         * its own alarm. */
        for (int i=0;i<SESSIONS;i++) if (sessions[i] && !enrolling) kill(sessions[i],SIGTERM);
    }
    int error=0,fd=management_socket(panel.own,panel.other,panel.ip,panel.port);
    /* Without waiting in accept, a connection that is gone again holds up nothing. */
    if (fd<0 || listen(fd,8) || fcntl(fd,F_SETFL,O_NONBLOCK)) error=errno;
    else if (if_nametoindex(panel.own)!=index) error=ENODEV;
    if (error && fd>=0) close(fd);
    if (!error) {
        panel.index=index;
        panel.fd=fd;
    }
    return error;
}

/* Waits for the next request. 0 when none came or the place is wanted. */
static int again(SSL *tls,int place)
{
    if (SSL_pending(tls)) return 1;
    int64_t since=ticks()+1;
    alarm(IDLE+PATIENCE);
    atomic_store(&places->idle[place],since);
    struct pollfd p={.fd=SSL_get_fd(tls),.events=POLLIN};
    int ready=0;
    /* A full house shows in the shared number, either here or to the parent. */
    if (!atomic_load(&places->wanted)) ready=poll(&p,1,IDLE*1000)>0;
    if (!atomic_compare_exchange_strong(&places->idle[place],&since,0)) return 0;
    return ready;
}

/* The longest waiting child makes room. */
static void make_room(void)
{
    atomic_store(&places->wanted,1);
    for (;;) {
        int oldest=-1;
        int64_t since=0;
        for (int i=0;i<SESSIONS;i++) {
            int64_t at=atomic_load(&places->idle[i]);
            if (sessions[i] && at>0 && (oldest<0 || at<since)) { oldest=i; since=at; }
        }
        if (oldest<0) return;
        if (!atomic_compare_exchange_strong(&places->idle[oldest],&since,LEAVE)) continue;
        kill(sessions[oldest],SIGTERM);
        return;
    }
}

int main(int argc,char **argv)
{
    if ((argc!=4 && argc!=5) || !geteuid() || !getegid()) return 1;
#ifdef PANEL_BILLING
    /* Enrollment stays in the read-only listener. */
    if (argc!=4 && strcmp(argv[4],"remote")) return 1;
#endif
    int remote=argc==5 && !strcmp(argv[4],"remote");
    const char *key=remote?REMOTE_TLS_DIR "server.key":TLS_DIR "server.key";
    const char *chain=remote?REMOTE_TLS_DIR "server.crt":TLS_DIR "server.crt";
    const char *name=remote?"kahaf-remote":"kahaf-https";
    char ip[INET6_ADDRSTRLEN],origin[80];
    unsigned char raw[16];
    int family=strchr(argv[3],':')?AF_INET6:AF_INET;
    if (inet_pton(family,argv[3],raw)!=1 || !inet_ntop(family,raw,ip,sizeof ip)) return 1;
    snprintf(origin,sizeof origin,family==AF_INET6?"https://[%s]:%d":"https://%s:%d",ip,PORT);
    struct stat st;
    if (lstat(key,&st) || !S_ISREG(st.st_mode) ||
        st.st_uid!=geteuid() || (st.st_mode&0077))
        return refuse(name,"the private key is missing, belongs to another account or is open to others");
    SSL_CTX *ctx=SSL_CTX_new(TLS_server_method());
    if (!ctx || !SSL_CTX_set_min_proto_version(ctx,TLS1_2_VERSION) ||
        !SSL_CTX_use_certificate_chain_file(ctx,chain) ||
        !SSL_CTX_use_PrivateKey_file(ctx,key,SSL_FILETYPE_PEM) ||
        !SSL_CTX_check_private_key(ctx) ||
        X509_check_ip_asc(SSL_CTX_get0_certificate(ctx),ip,0)!=1)
        return refuse(name,"the certificate cannot be used, or it is for another address");
    struct tm end;
    if (ASN1_TIME_to_tm(X509_get0_notAfter(SSL_CTX_get0_certificate(ctx)),&end)==1) panel_certificate=(int64_t)timegm(&end);
    SSL_CTX_set_options(ctx,SSL_OP_NO_COMPRESSION|SSL_OP_NO_RENEGOTIATION|SSL_OP_NO_TICKET);
    SSL_CTX_set_session_cache_mode(ctx,SSL_SESS_CACHE_OFF);
    Enrollment *gate=NULL;
    if (argc==5 && !remote) {
        X509 *cert=SSL_CTX_get0_certificate(ctx);
        if (X509_cmp_current_time(X509_get0_notBefore(cert))!=-1 ||
            X509_cmp_current_time(X509_get0_notAfter(cert))!=1) return 1;
        gate=mmap(NULL,sizeof *gate,PROT_READ|PROT_WRITE,MAP_SHARED|MAP_ANONYMOUS,-1,0);
        alarm(10);
        if (gate==MAP_FAILED || !enrollment_open(gate,argv[4])) return 1;
        alarm(0);
    }
    places=mmap(NULL,sizeof *places,PROT_READ|PROT_WRITE,MAP_SHARED|MAP_ANONYMOUS,-1,0);
    if (places==MAP_FAILED) return 1;
    panel.own=argv[1];
    panel.other=argv[2];
    panel.ip=ip;
    panel.port=PORT;
    panel.fd=-1;
#if defined(PANEL_REPORT_LAB) && defined(REPORT_GUEST)
#ifdef PANEL_MODE_LAB
    const char *address="10.23.1.3";
#else
    const char *address="10.23.1.1";
#endif
    if (gate || strcmp(argv[1],"eth0") || strcmp(argv[2],"eth1") || strcmp(ip,address)) return 1;
#elif defined(PANEL_REPORT_LAB)
    if (gate || strcmp(argv[1],"lo") || strcmp(argv[2],"-") || strcmp(ip,"127.0.0.1")) return 1;
    panel.other=NULL;
#if defined(PANEL_PAYMENT_LAB) || defined(PANEL_MODE_LAB)
    /* The preceding report lab can still have loopback connections in
     * TIME_WAIT. Let the kernel allocate a distinct loopback port. */
    panel.port=0;
    struct sockaddr_in bound={0};
    socklen_t length=sizeof bound;
    if (attach(0) || getsockname(panel.fd,(struct sockaddr *)&bound,&length) ||
        length!=sizeof bound || bound.sin_family!=AF_INET || !bound.sin_port) return 1;
    snprintf(origin,sizeof origin,"https://%s:%u",ip,(unsigned)ntohs(bound.sin_port));
#endif
#endif
    int error=attach(gate!=NULL);
    /* The panel waits for a network. Nobody waits for the others, and nothing
     * makes wrong arguments right. */
    if (error && (gate || !panel.other || error==EINVAL))
        return refuse(name,"the own network, the customer network or the address is not there, or the port is taken");
#ifdef PANEL_REPORT_LAB
    puts(origin);
    fflush(stdout);
#endif
    const char *said=NULL;
    waiting(name,&said,reason(error));
    signal(SIGPIPE,SIG_IGN);
    pid_t parent=getpid();
    unsigned active=0;
    int64_t checked=ticks();
    for (;;) {
        while (active) {
            int full=active>=SESSIONS;
            if (full) {
                /* A waiting child keeps its place until somebody else needs it. */
                struct pollfd p={.fd=panel.fd,.events=POLLIN};
                full=panel.fd>=0 && poll(&p,1,0)>0;
                if (full) make_room();
            }
            pid_t done=waitpid(-1,NULL,full?0:WNOHANG);
            if (!done) break;
            if (done<0) { if (errno==EINTR) continue; return 1; }
            for (int i=0;i<SESSIONS;i++) if (sessions[i]==done) sessions[i]=0;
            atomic_store(&places->wanted,0);
            active--;
        }
        if (gate && enrollment_status(gate)<=0) {
            if (panel.fd>=0) close(panel.fd);
            for (;;) {
                pid_t pid=waitpid(-1,NULL,0);
                if (pid<0 && errno!=EINTR) break;
            }
            int ok=atomic_load(&gate->remaining)==COMPLETE;
            OPENSSL_cleanse(gate,sizeof *gate);
            munmap(gate,sizeof *gate);
            return ok?0:1;
        }
        if (ticks()-checked>=2000) {
            waiting(name,&said,reason(attach(gate!=NULL)));
            checked=ticks();
        }
        struct pollfd p={.fd=panel.fd,.events=POLLIN};
        int ready=poll(&p,1,gate?200:active?1000:2000);
        if (!ready || (ready<0 && errno==EINTR)) continue;
        if (ready<0) return 1;
        if (active>=SESSIONS) continue;
        int fd=accept4(panel.fd,NULL,NULL,SOCK_CLOEXEC);
        if (fd<0) {
            if (errno==EINTR || errno==EAGAIN || errno==ECONNABORTED || errno==EPROTO) continue;
            return 1;
        }
        int place=0;
        while (sessions[place]) place++;
        atomic_store(&places->idle[place],0);
        pid_t pid=fork();
        if (!pid) {
            close(panel.fd);
            if (prctl(PR_SET_PDEATHSIG,SIGTERM,0,0,0) || getppid()!=parent) _exit(1);
            alarm(PATIENCE);
            const int now=1;
            setsockopt(fd,IPPROTO_TCP,TCP_NODELAY,&now,sizeof now);
            SSL *tls=SSL_new(ctx);
            if (tls && SSL_set_fd(tls,fd) && SSL_accept(tls)==1) {
                for (int n=1;serve(tls,origin,gate,n<REQUESTS) && again(tls,place);n++) alarm(PATIENCE);
                SSL_shutdown(tls);
            }
            _exit(0);
        }
        close(fd);
        if (pid<0) return 1;
        sessions[place]=pid;
        active++;
    }
}
