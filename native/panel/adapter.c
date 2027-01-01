/* Private, one-shot CGI. Only a trusted loopback TLS server may supply the
 * environment. Never install in a shared web root or run as root. */
#define _GNU_SOURCE
#include <inttypes.h>
#include "panel.h"
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

#ifndef RUNTIME
#define RUNTIME "/var/run/kahaf-admin"
#endif
#define CONTROL RUNTIME "/control.sock"
#ifdef PANEL_MODE_LAB
#define COOKIE "__Host-kahaf-mode="
#else
#define COOKIE "__Host-kahaf="
#endif
#define SEAL "; Path=/; Secure; HttpOnly; SameSite=Strict\r\n"

/* Only sent to /api/resume, so no other request carries it. */
#define STAY_COOKIE "__Secure-kahaf-stay="
#define STAY_SEAL "; Path=/api/resume; Secure; HttpOnly; SameSite=Strict\r\n"

int64_t panel_certificate;

#ifndef PANEL_LIBRARY
static const char *env(const char *key)
{
    const char *v=getenv(key);
    return v ? v : "";
}

#endif

/* Only a real sign-out or a missing worker deletes the cookie. Denial does not:
 * the request may come from an older tab, and the browser then holds the cookie
 * of a newer sign-in. A cookie that stays opens nothing. The worker keeps one
 * session, checks the cookie and the CSRF value of the same sign-in on every
 * request, and ends it itself on sign-out, a new sign-in, an hour without a request and after
 * 12 hours. */
static void headers(FILE *out,int status, const uint8_t *session,int logout)
{
    const char *reason=status==200?"OK":status==400?"Bad Request":
        status==409?"Conflict":status==507?"Insufficient Storage":status==404?"Not Found":status==403?"Forbidden":status==429?"Too Many Requests":"Service Unavailable";
#ifdef PANEL_LIBRARY
    fprintf(out,"HTTP/1.1 %d %s\r\n" SECURITY
            "Content-Type: application/json; charset=utf-8\r\n",status,reason);
#else
    fprintf(out,"Status: %d %s\r\nContent-Type: application/json; charset=utf-8\r\n"
           "Cache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\n",status,reason);
#endif
    if (session) {
        fprintf(out,"Set-Cookie: " COOKIE);
        for (int i=0;i<32;i++) fprintf(out,"%02x",session[i]);
        fprintf(out,SEAL);
    } else if (logout>=0 && (status==503 || logout)) {
        fprintf(out,"Set-Cookie: " COOKIE "; Max-Age=0" SEAL);
    }
    fprintf(out,"\r\n");
}

static int error_reply(FILE *out,int status)
{
    headers(out,status,NULL,0);
    fprintf(out,"{}");
    return 0;
}

static int number(const char *s,uint64_t *out)
{
    size_t n=strlen(s);
    if (!n || n>19 || (n>1 && *s=='0') || strspn(s,"0123456789")!=n) return 0;
    *out=strtoull(s,NULL,10);
    return *out<=INT64_MAX;
}

static int field(const char *s,uint8_t *dest,int owner)
{
    uint64_t n;
    if (!number(s,&n) || (owner && !n)) return 0;
    for (int i=7;i>=0;i--,n>>=8) dest[i]=(uint8_t)n;
    return 1;
}

static int unhex(const char *s,uint8_t *dest,size_t bytes)
{
    const char *hex="0123456789abcdef";
    if (strlen(s)!=2*bytes) return 0;
    for (size_t i=0;i<bytes;i++) {
        const char *a=strchr(hex,s[2*i]), *b=strchr(hex,s[2*i+1]);
        if (!a || !b) return 0;
        dest[i]=(uint8_t)((a-hex)*16+(b-hex));
    }
    return 1;
}

static ssize_t exchange_size(const uint8_t *packet,size_t len,uint8_t *reply,size_t most)
{
    struct sockaddr_un addr={.sun_family=AF_UNIX,.sun_path=CONTROL};
    struct stat st;
    uid_t uid=geteuid();
    gid_t gid=getegid();
    if (!uid || !gid || lstat(RUNTIME,&st) || !S_ISDIR(st.st_mode) ||
        st.st_uid!=uid || (st.st_mode&0077) || lstat(CONTROL,&st) ||
        !S_ISSOCK(st.st_mode) || st.st_uid!=uid || (st.st_mode&0777)!=0600) return -1;
    int fd=socket(AF_UNIX,SOCK_SEQPACKET|SOCK_CLOEXEC,0);
    if (fd<0) return -1;
    struct ucred peer;
    socklen_t size=sizeof peer;
    ssize_t n=-1;
    if (!connect(fd,(struct sockaddr *)&addr,sizeof addr) &&
        !getsockopt(fd,SOL_SOCKET,SO_PEERCRED,&peer,&size) && size==sizeof peer &&
        peer.pid>0 && peer.uid==uid && peer.gid==gid &&
        send(fd,packet,len,MSG_NOSIGNAL)==(ssize_t)len)
        n=recv(fd,reply,most,MSG_TRUNC);
    close(fd);
    return n;
}

#ifdef PANEL_BOT
/* For bot/, which has no browser in front of it. */
ssize_t panel_exchange(const uint8_t *packet,size_t len,uint8_t *reply,size_t most)
{
    return exchange_size(packet,len,reply,most);
}
#endif

static inline ssize_t exchange(const uint8_t *packet,size_t len,uint8_t *reply)
{
    return exchange_size(packet,len,reply,212);
}

static uint64_t value(const uint8_t *p)
{
    uint64_t n=0;
    for (int i=0;i<8;i++) n=(n<<8)|p[i];
    return n;
}

#ifdef PANEL_MODE_LAB
#include "mode.h"
#else
#ifdef PANEL_REPORTS
#include "usage.h"
#endif

static void string(FILE *out,const uint8_t *s,size_t n)
{
    putc('"',out);
    for (size_t i=0;i<n && s[i];i++) {
        if (s[i]<32 || s[i]=='"' || s[i]=='\\' || s[i]=='<') fprintf(out,"\\u%04x",s[i]);
        else putc(s[i],out);
    }
    putc('"',out);
}

#ifdef PANEL_PAYMENTS
static size_t customer_request(char *body,uint8_t *packet)
{
    char *id=strsep(&body,",");
    if (!field(id,packet+66,packet[1]==15)) return 0;
    if (packet[1]==16 || packet[1]==18 || packet[1]==20) return body ? 0 : 74;
    if (!body) return 0;
    if (packet[1]==15) return unhex(body,packet+74,16) ? 90 : 0;
    char *version=strsep(&body,",");
    if (!field(version,packet+74,0)) return 0;
    if (packet[1]==19 || packet[1]==21) {
        int count=packet[1]==19 ? 6 : 4;
        for (int i=0;i<count;i++) {
            char *part=strsep(&body,",");
            if (!part || !field(part,packet+82+i*8,0)) return 0;
        }
        return body ? 0 : 82+count*8;
    }
    if (packet[1]==17) {
        char *device=strsep(&body,",");
        char *old=strsep(&body,",");
        if (!body || !field(device,packet+82,0)) return 0;
        size_t a=strlen(old),b=strlen(body);
        const char *hex="0123456789ABCDEF";
        if ((a && a!=12) || (b && b!=12) || strspn(old,hex)!=a || strspn(body,hex)!=b) return 0;
        packet[90]=(uint8_t)a;
        memcpy(packet+91,old,a);
        memcpy(packet+91+a,body,b);
        return 91+a+b;
    }
    const unsigned max[]={999,999999,21991231,9999};
    for (int i=0;i<4;i++) {
        char *part=strsep(&body,",");
        if (!part) return 0;
        uint64_t v;
        if (i==3 && !strcmp(part,"-1")) v=0;
        else {
            if (!number(part,&v) || v>max[i]) return 0;
            if (i==3) v++;
        }
        for (int k=3;k>=0;k--,v>>=8) packet[82+i*4+k]=(uint8_t)v;
    }
    char *phone=strsep(&body,",");
    if (!body || !*body || strlen(body)>128 || strlen(phone)>24) return 0;
    packet[98]=(uint8_t)strlen(body);
    memcpy(packet+99,body,packet[98]);
    memcpy(packet+99+packet[98],phone,strlen(phone));
    return 99+packet[98]+strlen(phone);
}

static int customer_reply(FILE *out,const uint8_t *packet,const uint8_t *data)
{
    uint64_t owner=value(data),expected=value(packet+66);
    if (owner>INT64_MAX || (owner!=expected && (packet[1]!=14 || expected)) ||
        (!owner && packet[1]!=16)) return error_reply(out,503);
    if (packet[1]==20 && (value(data+8)>INT64_MAX || value(data+16)>INT64_MAX ||
        value(data+24)>9999 || value(data+32)>9999 || value(data+40)>2)) return error_reply(out,503);
    if (packet[1]==18) {
        for (int i=1;i<9;i++) if (value(data+8*i)>INT64_MAX) return error_reply(out,503);
        if (value(data+48)>2147483648ULL || value(data+56)>1 || value(data+64)>1)
            return error_reply(out,503);
    }
    headers(out,200,NULL,0);
    fprintf(out,"{\"owner\":\"%" PRIu64 "\"",owner);
    if (packet[1]==20) {
        const char *keys[]={"version","revision","down","up","priority"};
        for (int i=0;i<5;i++) fprintf(out,",\"%s\":\"%" PRIu64 "\"",keys[i],value(data+8+8*i));
    } else if (packet[1]==18) {
        const char *keys[]={"version","revision","fee","credit","end","graceCode","blocked","forced"};
        for (int i=0;i<8;i++) fprintf(out,",\"%s\":\"%" PRIu64 "\"",keys[i],value(data+8+8*i));
    } else if (packet[1]==14 || packet[1]==17 || packet[1]==19 || packet[1]==21) {
        fprintf(out,",\"approval\":\"");
        for (int i=8;i<24;i++) fprintf(out,"%02x",data[i]);
        fputc('"',out);
    } else if (packet[1]==16) {
        fprintf(out,",\"version\":\"%" PRIu64 "\",\"cap\":\"%u\",\"today\":\"%u\",\"name\":",
                value(data+8),small(data+16,4),small(data+20,4));
        string(out,data+24,129);
        fprintf(out,",\"phone\":");
        string(out,data+153,33);
    }
    fputc('}',out);
    return 0;
}
#endif

/* Status 6 is an unreliable clock and 7 is a storage failure. Neither ends
 * the session. */
static int refused(FILE *out,unsigned status)
{
    return error_reply(out,status==2?403:status==3?429:status==4?400:
        status==6?409:status==7?507:503);
}

#ifdef PANEL_BILLING
#include "transfer.h"
#ifndef PANEL_UPLOAD
#define PANEL_UPLOAD RUNTIME "/firmware.bin"
#endif
#include "firmware.h"
#include "stay.h"
#include "watch.h"
#endif
#ifdef PANEL_STATUS
#include "overview.h"
#endif

#ifndef PANEL_LIBRARY
int main(void)
{
    FILE *out=stdout;
    alarm(30);
    uint64_t port,len;
    char origin[48],body[257];
    if (!number(env("SERVER_PORT"),&port) || !port || port>65535) return error_reply(out,403);
    strcpy(origin,"https://127.0.0.1");
    if (port!=443) snprintf(origin,sizeof origin,"https://127.0.0.1:%" PRIu64,port);
    if (strcmp(env("HTTPS"),"on") || strcmp(env("REMOTE_ADDR"),"127.0.0.1") ||
        strcmp(env("SERVER_ADDR"),"127.0.0.1") || strcmp(env("HTTP_HOST"),origin+8) ||
        strcmp(env("HTTP_ORIGIN"),origin) || strcmp(env("REQUEST_METHOD"),"POST") ||
        *env("HTTP_TRANSFER_ENCODING") || *env("QUERY_STRING")) return error_reply(out,403);
    if (strcmp(env("CONTENT_TYPE"),"application/octet-stream") ||
        !number(env("CONTENT_LENGTH"),&len) || !len || len>256 ||
        fread(body,1,len,stdin)!=len || memchr(body,0,len)) return error_reply(out,400);
    return panel_request(out,env("REQUEST_URI"),env("HTTP_COOKIE"),
                         env("HTTP_X_KAHAF_CSRF"),body,len);
}
#endif

static void customer_row(FILE *out,const uint8_t *data)
{
    const char *states[]={"Invalid","Blocked","Expired","Free","Active","Grace"};
    const char *keys[]={"id","devices","cap","fee","end"};
    putc('{',out);
    for (int i=0;i<5;i++) fprintf(out,"\"%s\":\"%" PRIu64 "\",",keys[i],value(data+8*i));
    fprintf(out,"\"state\":\"%s\",\"name\":",states[value(data+40)]);
    string(out,data+48,129);
    fprintf(out,",\"phone\":");
    string(out,data+177,33);
    putc('}',out);
}

#ifdef PANEL_BILLING
#include "bundle.h"
#endif

int panel_request(FILE *out,const char *route,const char *cookie,
                  const char *csrf,char *body,size_t len)
{
#ifdef PANEL_BILLING
    if (!strncmp(route,"/api/backup-",12) || !strncmp(route,"/api/record-",12) || !strcmp(route,"/api/clock"))
        return transfer_request(out,route,cookie,csrf,body,len);
    if (!strcmp(route,"/api/firmware")) return firmware_request(out,cookie,csrf,body,len);
    if (!strcmp(route,"/api/stay") || !strcmp(route,"/api/resume"))
        return stay_request(out,!strcmp(route,"/api/resume"),cookie,csrf,body,len);
    if (!strcmp(route,"/api/watch") || !strcmp(route,"/api/alerts"))
        return watch_request(out,!strcmp(route,"/api/alerts"),cookie,csrf,body,len);
    if (!strcmp(route,"/api/customer-rows")) return rows_request(out,cookie,csrf,body,len);
    if (!strcmp(route,"/api/dues-pages")) return dues_request(out,cookie,csrf,body,len);
    if (!strcmp(route,"/api/usage-chart")) return chart_request(out,cookie,csrf,body,len);
#endif
    if (!len || len>BODY_LIMIT || (len>256 && strcmp(route,"/api/review") && strcmp(route,"/api/uplink")) ||
        memchr(body,0,len)) return error_reply(out,400);
    body[len]=0;
#ifdef PANEL_STATUS
    if (!strcmp(route,"/api/status")) return status_reply(out,cookie,csrf,body);
#endif
    const char *routes[]={"","/api/login","/api/logout","/api/customers","/api/devices"};
    int op=1;
    while (op<=4 && strcmp(route,routes[op])) op++;
#ifdef PANEL_REPORTS
#ifdef PANEL_PAYMENTS
    if (op==5 && !strcmp(route,"/api/ledger-copy")) op=25;
    if (op==5 && !strcmp(route,"/api/ledger-review")) op=26;
    if (op==5 && !strcmp(route,"/api/ledger-extra")) op=28;
    if (op==5 && !strcmp(route,"/api/ledger-cancel")) op=29;
#ifdef PANEL_BILLING
    if (op==5 && !strcmp(route,"/api/ledger-restore")) op=27;
    if (op==5 && !strcmp(route,"/api/ledger-list")) op=30;
    if (op==5 && !strcmp(route,"/api/ledger-delete")) op=70;
    if (op==5 && !strcmp(route,"/api/usage-status")) op=45;
    if (op==5 && !strcmp(route,"/api/access-status")) op=46;
    if (op==5 && !strcmp(route,"/api/nearby")) op=47;
    if (op==5 && !strcmp(route,"/api/nearby-other")) op=97;
    if (op==5 && !strcmp(route,"/api/seen")) op=62;
    if (op==5 && !strcmp(route,"/api/check")) op=68;
    if (op==5 && !strcmp(route,"/api/find")) op=69;
    if (op==5 && !strcmp(route,"/api/names")) op=73;
    if (op==5 && !strcmp(route,"/api/usage-totals")) op=63;
    if (op==5 && !strcmp(route,"/api/device-totals")) op=110;
    if (op==5 && !strcmp(route,"/api/drive-state")) op=111;
    if (op==5 && !strcmp(route,"/api/usage-hours")) op=67;
    if (op==5 && !strcmp(route,"/api/services")) op=48;
    if (op==5 && !strcmp(route,"/api/service-set")) op=53;
    if (op==5 && !strcmp(route,"/api/wifi")) op=54;
    if (op==5 && !strcmp(route,"/api/dhcp")) op=55;
    if (op==5 && !strcmp(route,"/api/restart")) op=56;
    if (op==5 && !strcmp(route,"/api/preview")) op=57;
    if (op==5 && !strcmp(route,"/api/usage-keep")) op=58;
    if (op==5 && !strcmp(route,"/api/mode")) op=58;
    if (op==5 && !strcmp(route,"/api/uplink")) op=59;
    if (op==5 && !strcmp(route,"/api/radio")) op=64;
    if (op==5 && !strcmp(route,"/api/line")) op=65;
    if (op==5 && !strcmp(route,"/api/guest")) op=66;
    if (op==5 && !strcmp(route,"/api/reach")) op=71;
    if (op==5 && !strcmp(route,"/api/foreign")) op=72;
    if (op==5 && !strcmp(route,"/api/live")) op=76;
    if (op==5 && !strcmp(route,"/api/monitor")) op=77;
    if (op==5 && !strcmp(route,"/api/guest-codes")) op=78;
    if (op==5 && !strcmp(route,"/api/guest-code")) op=79;
    if (op==5 && !strcmp(route,"/api/payqr")) op=82;
    if (op==5 && !strcmp(route,"/api/payqr-save")) op=83;
    if (op==5 && !strcmp(route,"/api/words")) op=94;
    if (op==5 && !strcmp(route,"/api/words-save")) op=95;
    if (op==5 && !strcmp(route,"/api/words-page")) op=96;
    if (op==5 && !strcmp(route,"/api/claims")) op=84;
    if (op==5 && !strcmp(route,"/api/claim-refuse")) op=85;
    if (op==5 && !strcmp(route,"/api/postpone")) op=86;
    if (op==5 && !strcmp(route,"/api/plan-batch")) op=100;
    if (op==5 && !strcmp(route,"/api/last-batch")) op=101;
    if (op==5 && !strcmp(route,"/api/journal")) op=102;
    if (op==5 && !strcmp(route,"/api/sessions")) op=104;
    if (op==5 && !strcmp(route,"/api/cards")) op=106;
    if (op==5 && !strcmp(route,"/api/text-save")) op=107;
    if (op==5 && !strcmp(route,"/api/conflicts")) op=108;
    if (op==5 && !strcmp(route,"/api/book")) op=109;
    if (op==5 && !strcmp(route,"/api/statement")) op=103;
    if (op==5 && !strcmp(route,"/api/dues")) op=99;
    if (op==5 && !strcmp(route,"/api/tariff")) op=98;
    if (op==5 && !strcmp(route,"/api/postponed")) op=87;
    if (op==5 && !strcmp(route,"/api/bot")) op=88;
    if (op==5 && !strcmp(route,"/api/bot-save")) op=89;
    if (op==5 && !strcmp(route,"/api/bot-code")) op=90;
    if (op==5 && !strcmp(route,"/api/bot-drop")) op=91;
#else
    if (op==5 && !strcmp(route,"/api/ledger-stage")) op=27;
#endif
    if (op==5 && !strcmp(route,"/api/portal-read")) op=22;
    if (op==5 && !strcmp(route,"/api/portal-review")) op=23;
    if (op==5 && !strcmp(route,"/api/portal-confirm")) op=24;
    if (op==5 && !strcmp(route,"/api/customer-review")) op=14;
    if (op==5 && !strcmp(route,"/api/customer-confirm")) op=15;
    if (op==5 && !strcmp(route,"/api/profile")) op=16;
    if (op==5 && !strcmp(route,"/api/device-review")) op=17;
    if (op==5 && !strcmp(route,"/api/plan")) op=18;
    if (op==5 && !strcmp(route,"/api/plan-review")) op=19;
    if (op==5 && !strcmp(route,"/api/rates")) op=20;
    if (op==5 && !strcmp(route,"/api/rates-review")) op=21;
    if (op==5 && !strcmp(route,"/api/note")) op=12;
    if (op==5 && !strcmp(route,"/api/collection")) op=11;
    if (op==5 && !strcmp(route,"/api/review")) op=9;
    if (op==5 && !strcmp(route,"/api/confirm")) op=10;
#elif defined(PAIR_REVIEW_LAB)
    if (op==5 && !strcmp(route,"/api/pair-review")) op=30;
    if (op==5 && !strcmp(route,"/api/pair-check")) op=31;
    if (op==5 && !strcmp(route,"/api/pair-cancel")) op=32;
    if (op==5 && !strcmp(route,"/api/traffic-preview")) op=33;
    if (op==5 && !strcmp(route,"/api/traffic-check")) op=34;
    if (op==5 && !strcmp(route,"/api/traffic-cancel")) op=35;
#endif
    if (op==5 && !strcmp(route,"/api/quote")) op=8;
    if (op==5 && !strcmp(route,"/api/billing")) op=7;
    if (op==5 && strcmp(route,"/api/usage")) return error_reply(out,400);
#else
    if (op>4) return error_reply(out,400);
#endif
    uint8_t packet[BODY_LIMIT+2]={1,(uint8_t)op};
#ifdef PANEL_BILLING
    /* Room for a page of the collection list, DUES_REPLY in policy. */
    enum { PAGE=3855 };
#else
    enum { PAGE=211 };
#endif
    uint8_t reply[PAGE+1];
    size_t bytes=66;
    if (op==1) {
        memcpy(packet+2,body,len);
        bytes=len+2;
    } else {
        if (strncmp(cookie,COOKIE,strlen(COOKIE)) ||
            !unhex(cookie+strlen(COOKIE),packet+2,32) ||
            !unhex(csrf,packet+34,32)) return error_reply(out,403);
#ifdef PANEL_REPORTS
#ifdef PANEL_PAYMENTS
        if (op>=22) {
            size_t size=len/2;
            if ((op==22 && size!=10) || (op==23 && (size<28 || size>127)) ||
                ((op==24 || (op>=27 && op<30)) && size!=16) || ((op==25 || op==26 || op==30 || op==45 || op==46 || op==48 || op==68 || op==72 || op==82 || op==88 || op==90 || op==91 || op==111) && size!=1) || (op==89 && size!=80) || ((op==47 || op==62 || op==76 || op==77) && size!=6) || ((op==73 || op==78 || op==84 || op==87 || op==99 || op==106) && size!=8) || ((op==83 || op==107) && (size<4 || size>113)) || (op==108 && size!=1) || (op==109 && size!=37) || (op==86 && size!=20) || (op==85 && size!=24) || (op==94 && size!=2) || (op==95 && (size<3 || size>113)) || (op==96 && size!=3) || (op==102 && size!=16 && (size<34 || size>121)) || (op==104 && size!=1) || (op==103 && size!=24) || (op==101 && size!=1) || (op==100 && size!=17 && size!=65) || (op==98 && size!=17 && size!=19) || (op==97 && size!=7) || (op==79 && size!=14) || ((op==53 || op==63) && size!=(op==53 ? 3 : 5)) || (op==54 && size!=109) || (op==55 && size!=17) || (op==56 && size!=9) || (op==57 && size!=10) || ((op==58 || op==71) && size!=3) || (op==59 && size!=133) || (op==64 && size!=16) || ((op==65 || op==70) && size!=9) || (op==66 && size!=107) || ((op==67 || op==110) && size!=9) || (op==69 && (size<9 || size>128)) || !unhex(body,packet+66,size)) return error_reply(out,400);
            bytes+=size;
        } else if (op>=14 && !(bytes=customer_request(body,packet))) return error_reply(out,400);
        if (op==11 && !(bytes=collection_request(body,packet))) return error_reply(out,400);
        if ((op==9 || op==10) && !(bytes=payment_request(body,packet))) return error_reply(out,400);
#elif defined(PAIR_REVIEW_LAB)
        if (op>=30) {
            size_t size=op==33 ? len/2 : op==30 ? 1 : 16;
            if (size>113) return error_reply(out,400);
            if (!unhex(body,packet+66,size)) return error_reply(out,400);
            bytes+=size;
        }
#endif
        if (op==8 && !(bytes=quote_request(body,packet))) return error_reply(out,400);
        if (op==5 && !(bytes=usage_request(body,packet))) return error_reply(out,400);
#endif
        if (op==2 && strcmp(body,"-")) return error_reply(out,400);
        if (op==3) {
            if (!field(body,packet+66,0)) return error_reply(out,400);
            bytes=74;
        }
        if (op==4 || op==7 || op==12) {
            char *comma=strchr(body,',');
            if (!comma) return error_reply(out,400);
            *comma=0;
            if (!field(body,packet+66,1) || !field(comma+1,packet+74,0)) return error_reply(out,400);
            bytes=82;
        }
    }
    ssize_t n=exchange_size(packet,bytes,reply,sizeof reply);
#ifdef PANEL_PAYMENTS
    enum { LAST=113 };
#else
    enum { LAST=197 };
#endif
    const int expected[]={0,65,1,211,21,191,0,81,65,97,82,184,211,0,25,9,187,25,73,25,49,25,211,17,9,2,201,2,49,2,LAST,2,2,93,2,2};
    if (n<1 || (reply[0] ? n!=1 : n!=(op==104 ? 2 : op==100 ? 17 : op==98 ? 15 : op==45 ? 23 : op==46 ? 16 : op==47 || op==73 || op==76 || op==82 || op==87 || op==94 || op==96 || op==97 || op==101 || op==102 || op==103 || op==110 ? 1611 : op==99 || op==109 ? PAGE : op==106 ? 1611 : op==107 ? 2 : op==108 ? 1666 : op==86 ? 46 : op==84 ? 1602 : op==48 || op==53 || op==68 ? 5 : op==54 || op==66 ? 50 : op==55 ? 25 : op==56 || op==65 || op==77 ? 7 : op==57 ? 1608 : op==58 ? 3 : op==71 ? 13 : op==111 ? 28 : op==59 ? 97 : op==64 ? 21 : op==62 ? 1059 : op==63 || op==69 ? 203 : op==67 ? 199 : op==88 ? 110 : op==70 || op==79 || op==83 || op==85 || op==95 || (op>=89 && op<=91) ? 2 : op==78 ? 1403 : op==72 ? 251 : expected[op]))) return error_reply(out,503);
#ifdef PANEL_BILLING
    /* An automatic request, like the overview: an older tab must not delete
     * the cookie of a newer sign-in. */
    if ((op==76 || op==88 || op==111) && reply[0]==2) {
        headers(out,403,NULL,-1);
        fputs("{}",out);
        return 0;
    }
#endif
#ifdef PANEL_REPORTS
    if (op==5 && !reply[0]) return usage_reply(out,reply);
    if (op>=22 && !reply[0]) {
        headers(out,200,NULL,0);
        fputs("{\"frame\":\"",out);
        for (ssize_t i=1;i<n;i++) fprintf(out,"%02x",reply[i]);
        fputs("\"}",out);
        return 0;
    }
#ifdef PANEL_PAYMENTS
    if (op>=14 && !reply[0]) return customer_reply(out,packet,reply+1);
    if (op==12 && !reply[0]) {
        unsigned method=reply[17],length=reply[18];
        if (memcmp(reply+1,packet+66,16) || method>5 || length>192 ||
            (!method && length) || memchr(reply+19,0,length)) return error_reply(out,503);
        for (size_t i=19+length;i<211;i++) if (reply[i]) return error_reply(out,503);
        headers(out,200,NULL,0);
        fprintf(out,"{\"method\":\"%s\",\"reference\":",methods[method]);
        string(out,reply+19,length);
        fputc('}',out);
        return 0;
    }
    if (op==11 && !reply[0]) return collection_reply(out,packet,reply+1);
#endif
    if (op==8 && !reply[0]) return quote_reply(out,packet,reply+1);
    if ((op==7 || op>=9) && !reply[0]) return billing_reply(out,packet,reply+1);
    if ((op==5 || op>=7) && reply[0]==1) return error_reply(out,404);
#endif
    if (reply[0]==1 && op>=3) {
        headers(out,200,NULL,0);
        fprintf(out,"null");
        return 0;
    }
    if (reply[0]) return refused(out,reply[0]);
    const uint8_t *data=reply+1;
    if (op==3 && value(data+40)>=6) return error_reply(out,503);
    headers(out,200,op==1?data:NULL,op==2);
    if (op==1) {
        fprintf(out,"{\"csrf\":\"");
        for (int i=32;i<64;i++) fprintf(out,"%02x",data[i]);
        fprintf(out,"\"}");
    } else if (op==2) fprintf(out,"{}");
    else if (op==3) {
        customer_row(out,data);
    } else {
        fprintf(out,"{\"id\":\"%" PRIu64 "\",\"mac\":",value(data));
        string(out,data+8,12);
        putc('}',out);
    }
    return 0;
}
#endif
