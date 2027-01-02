#define _GNU_SOURCE
#include "../../portal/http.h"
#include "../../portal/identity.h"
#include "../../portal/crowd.h"
#include "../../portal/attempts.h"
#include "../../policy/guest_code.h"
#include "../../policy/guard.h"
#include "../../policy/portal_settings.h"
#include "../../policy/claims.h"
#include "../../policy/payqr.h"
#include "../../policy/beam.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#define HOST "10.23.2.1:8080"
#define GET "GET / HTTP/1.1\r\nHost: " HOST "\r\n"
#define POST "POST /ack HTTP/1.1\r\nHost: " HOST "\r\n"
#define SAME "Origin: http://" HOST "\r\n"
#define FORM "Content-Type: application/x-www-form-urlencoded\r\n"
#define CODE "POST /guest HTTP/1.1\r\nHost: " HOST "\r\n"
#define TELL_ "POST /paid HTTP/1.1\r\nHost: " HOST "\r\n"
#define SIZE "Content-Length: 38\r\n"

static int parse(const char *text,size_t n,Ask *ask)
{
    /* Exact allocation, so the sanitizer sees any read past the input. */
    char *data=malloc(n);
    assert(data);
    memcpy(data,text,n);
    int rc=http_head(data,n,HOST,ask);
    free(data);
    return rc;
}

static void requests(void)
{
    /* A request line shorter than the protocol name, for another site. The
     * parser once compared bytes in front of the input here. */
    for (const char *line[]={"GET /","GET / ","GET / 1","GET /aaa"},**one=line;one<line+4;one++) {
        char text[64];
        Ask none;
        int n=snprintf(text,sizeof text,"%s\r\nHost: other.example\r\n\r\n",*one);
        assert(parse(text,(size_t)n,&none)==400);
    }
    Ask ask;
    static const struct { int status; const char *text; } cases[]={
        {200,GET "\r\n"},{200,GET "User-Agent: x\r\nAccept: */*\r\n\r\n"},
        {200,POST SAME FORM SIZE "\r\n"},
        {200,POST SAME FORM SIZE "Sec-Fetch-Site: same-origin\r\n\r\n"},
        {200,CODE SAME FORM "Content-Length: 11\r\n\r\n"},{200,CODE SAME FORM "Content-Length: 96\r\n\r\n"},
        {400,CODE SAME FORM "Content-Length: 97\r\n\r\n"},{400,CODE SAME FORM "Content-Length: 0\r\n\r\n"},
        {400,CODE SAME FORM "Content-Length: 011\r\n\r\n"},{400,CODE SAME FORM "Content-Length: 1a\r\n\r\n"},
        {400,CODE SAME FORM "Content-Length: 100\r\n\r\n"},{400,CODE SAME FORM "Content-Length: -1\r\n\r\n"},
        {400,CODE SAME FORM "Content-Length:\r\n\r\n"},{400,CODE SAME FORM "\r\n"},
        {400,CODE SAME FORM "Content-Length: 3\r\n\r\nabcd"},{400,POST SAME FORM "Content-Length: 11\r\n\r\n"},
        {403,CODE FORM "Content-Length: 11\r\n\r\n"},{403,CODE SAME "Content-Length: 11\r\n\r\n"},
        {403,CODE SAME FORM "Content-Length: 11\r\nSec-Fetch-Site: cross-site\r\n\r\n"},
        {200,"GET /guest HTTP/1.1\r\nHost: " HOST "\r\n\r\n"},{200,"GET /welcome HTTP/1.1\r\nHost: " HOST "\r\n\r\n"},
        {405,"POST /welcome HTTP/1.1\r\nHost: " HOST "\r\n\r\n"},{405,"PUT /guest HTTP/1.1\r\nHost: " HOST "\r\n\r\n"},
        {404,"GET /guest?code=K7M4 HTTP/1.1\r\nHost: " HOST "\r\n\r\n"},{404,"POST /guest/ HTTP/1.1\r\nHost: " HOST "\r\n\r\n"},
        {200,"GET /paid HTTP/1.1\r\nHost: " HOST "\r\n\r\n"},{200,"GET /sent HTTP/1.1\r\nHost: " HOST "\r\n\r\n"},
        {200,TELL_ SAME FORM "Content-Length: 1\r\n\r\n"},{200,TELL_ SAME FORM "Content-length: 760\r\n\r\n"},
        {400,TELL_ SAME FORM "Content-Length: 761\r\n\r\n"},{400,TELL_ SAME FORM "Content-Length: 1000\r\n\r\n"},
        {400,TELL_ SAME FORM "\r\n"},{403,TELL_ FORM "Content-Length: 9\r\n\r\n"},{403,TELL_ "Origin: http://evil.example\r\n" FORM "Content-Length: 9\r\n\r\n"},
        {405,"POST /sent HTTP/1.1\r\nHost: " HOST "\r\n\r\n"},{404,"GET /paid?x=1 HTTP/1.1\r\nHost: " HOST "\r\n\r\n"},
        {0,"GET / HTTP/1.1\r\nHos"},{0,""},
        {400,"GET / HTTP/1.1\r\n\r\n"},{302,"GET / HTTP/1.1\r\nHost: evil.example\r\n\r\n"},
        {302,"GET /generate_204?x=1 HTTP/1.1\r\nHost: example.net\r\n\r\n"},
        {302,"GET / HTTP/1.1\r\nHost: 10.23.2.1\r\n\r\n"},
        {400,"GET / HTTP/1.1\r\nHost: \r\n\r\n"},{302,"GET / HTTP/1.0\r\nHost: example.net\r\n\r\n"},
        /* What iPhone, Android and Windows ask when they join a network. */
        {302,"GET /hotspot-detect.html HTTP/1.0\r\nHost: captive.apple.com\r\nConnection: close\r\n"
             "User-Agent: CaptiveNetworkSupport-443.0.1 wispr\r\n\r\n"},
        {302,"GET /generate_204 HTTP/1.1\r\nUser-Agent: Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 "
             "(KHTML, like Gecko) Chrome/60.0.3112.32 Safari/537.36\r\nHost: connectivitycheck.gstatic.com\r\n"
             "Connection: Keep-Alive\r\nAccept-Encoding: gzip\r\n\r\n"},
        {302,"GET /connecttest.txt HTTP/1.1\r\nConnection: Close\r\nUser-Agent: Microsoft NCSI\r\n"
             "Host: www.msftconnecttest.com\r\n\r\n"},
        {400,"GET / HTTP/1.2\r\nHost: example.net\r\n\r\n"},{400,"GET / HTTP/0.9\r\nHost: example.net\r\n\r\n"},
        {400,"GET / HTTP/1.0\r\n\r\n"},{400,"POST / HTTP/1.0\r\nHost: example.net\r\n\r\n"},
        {200,"GET / HTTP/1.0\r\nHost: " HOST "\r\n\r\n"},
        {200,"GET /done HTTP/1.1\r\nHost: " HOST "\r\n\r\n"},{200,"GET /bill HTTP/1.0\r\nHost: " HOST "\r\n\r\n"},
        {404,"GET /done/ HTTP/1.1\r\nHost: " HOST "\r\n\r\n"},{404,"GET /bill?x HTTP/1.1\r\nHost: " HOST "\r\n\r\n"},
        {405,"POST /done HTTP/1.1\r\nHost: " HOST "\r\n\r\n"},{405,"HEAD /bill HTTP/1.1\r\nHost: " HOST "\r\n\r\n"},
        {400,"GET /done HTTP/1.1\r\nHost: " HOST "\r\n" SIZE "\r\n"},
        {400,"POST /ack HTTP/1.1\r\nHost: example.net\r\n\r\n"},{400,"GET\r\nHost: example.net\r\n\r\n"},
        {400,"GET / HTTP/1.1\r\nHost: example.net\r\n" SIZE "\r\n"},{400,"GET / HTTP/1.1\r\nHost: example.net\r\n\r\nextra"},
        {400,"GET / HTTP/1.1\r\nHost: example.net\r\nX-Real-IP: 10.23.2.11\r\n\r\n"},{400,GET "host: " HOST "\r\n\r\n"},
        {400,GET SIZE "\r\n"},{400,GET "\r\nextra"},{400,GET " folded\r\n\r\n"},{400,GET ": x\r\n\r\n"},
        {400,GET "No colon\r\n\r\n"},{400,GET "X-Forwarded-For: 10.23.2.11\r\n\r\n"},
        {400,GET "Forwarded: for=10.23.2.11\r\n\r\n"},{400,GET "X-Real-IP: 10.23.2.11\r\n\r\n"},
        {400,GET "X: a\nY: b\r\n\r\n"},{400,GET "X: \xff\r\n\r\n"},{400,GET "X: a\rb\r\n\r\n"},
        {400,POST SAME FORM "\r\n"},{400,POST SAME FORM "Content-Length: 038\r\n\r\n"},
        {400,POST SAME FORM SIZE "Transfer-Encoding: chunked\r\n\r\n"},
        {400,POST SAME FORM SIZE "Expect: 100-continue\r\n\r\n"},
        {403,POST FORM SIZE "\r\n"},{403,POST "Origin: null\r\n" FORM SIZE "\r\n"},
        {403,POST "Origin: http://10.23.2.1\r\n" FORM SIZE "\r\n"},
        {403,POST "Origin: https://" HOST "\r\n" FORM SIZE "\r\n"},
        {403,POST SAME SIZE "\r\n"},{403,POST SAME SIZE "Content-Type: text/plain\r\n\r\n"},
        {403,POST SAME FORM SIZE "Sec-Fetch-Site: cross-site\r\n\r\n"},
        {404,"GET /app.js HTTP/1.1\r\nHost: " HOST "\r\n\r\n"},
        {200,"GET /look/sat.webp HTTP/1.1\r\nHost: " HOST "\r\n\r\n"},{200,"GET /look/taka.woff2 HTTP/1.1\r\nHost: " HOST "\r\n\r\n"},
        {404,"GET /look/ HTTP/1.1\r\nHost: " HOST "\r\n\r\n"},{404,"GET /look/../state HTTP/1.1\r\nHost: " HOST "\r\n\r\n"},
        {404,"GET /look/sat.webp? HTTP/1.1\r\nHost: " HOST "\r\n\r\n"},{404,"GET /look/sat.web HTTP/1.1\r\nHost: " HOST "\r\n\r\n"},
        {404,"HEAD /look/sat.webp HTTP/1.1\r\nHost: " HOST "\r\n\r\n"},{400,"GET /look/sat.webp HTTP/1.1\r\nHost: " HOST "\r\n" SIZE "\r\n"},
        {302,"GET /look/sat.webp HTTP/1.1\r\nHost: example.net\r\n\r\n"},
        {404,"POST /api/login HTTP/1.1\r\nHost: " HOST "\r\n\r\n"},
        {404,"GET http://" HOST "/ HTTP/1.1\r\nHost: " HOST "\r\n\r\n"},{404,"GET\r\nHost: " HOST "\r\n\r\n"},
        {405,"PUT / HTTP/1.1\r\nHost: " HOST "\r\n\r\n"},{405,"GET /ack HTTP/1.1\r\nHost: " HOST "\r\n\r\n"}
    };
    for (size_t i=0;i<sizeof cases/sizeof *cases;i++) {
        size_t n=strlen(cases[i].text);
        int rc=parse(cases[i].text,n,&ask);
        if (rc!=cases[i].status) fprintf(stderr,"case %zu gave %d\n",i,rc);
        assert(rc==cases[i].status);
        for (size_t cut=0;rc==302 && cut<n;cut++) assert(!parse(cases[i].text,cut,&ask));
        /* A cut request is incomplete or refused, never accepted. */
        for (size_t cut=0;rc==200 && cut<n;cut++) assert(!parse(cases[i].text,cut,&ask));
    }
    assert(parse(POST SAME FORM SIZE "\r\ntoken=",strlen(POST SAME FORM SIZE "\r\ntoken="),&ask)==200 && ask.route==ACK && ask.body==ACK_BYTES);
    const char *join=CODE SAME FORM "Content-Length: 11\r\n\r\ncode=";
    assert(parse(join,strlen(join),&ask)==200 && ask.route==JOIN && ask.body==11 && ask.head==strlen(join)-5);
    /* Which requests of other sites ask only for the state of the connection. */
    static const struct { bool check; int status; const char *site,*path,*text; } others[]={
        {true,302,"connectivitycheck.gstatic.com","/generate_204","GET /generate_204 HTTP/1.1\r\nHost: connectivitycheck.gstatic.com\r\n\r\n"},
        {true,302,"x.example:80","/gen_204?a=1","GET /gen_204?a=1 HTTP/1.1\r\nHost: x.example:80\r\n\r\n"},
        {true,302,"Captive.Apple.com","/","GET / HTTP/1.0\r\nHost: Captive.Apple.com\r\n\r\n"},
        {true,302,"www.apple.com","/library/test/success.html","GET /library/test/success.html HTTP/1.0\r\nHost: www.apple.com\r\n\r\n"},
        {true,302,"www.msftconnecttest.com:80","/redirect","GET /redirect HTTP/1.1\r\nHost: www.msftconnecttest.com:80\r\n\r\n"},
        {false,302,"site.example","/generate_2045","GET /generate_2045 HTTP/1.1\r\nHost: site.example\r\n\r\n"},
        {false,302,"xcaptive.apple.com","/a/b?c=d&e","GET /a/b?c=d&e HTTP/1.1\r\nHost: xcaptive.apple.com\r\n\r\n"},
        {true,400,"site.example","/generate_204","HEAD /generate_204 HTTP/1.1\r\nHost: site.example\r\n\r\n"},
        {false,400,"site.example","/generate_204","POST /generate_204 HTTP/1.1\r\nHost: site.example\r\nContent-Length: 1\r\n\r\nx"},
        {false,400,"site.example","/","GET / HTTP/1.1\r\nAuthorization: Basic x\r\nHost: site.example\r\n\r\n"}
    };
    for (size_t i=0;i<sizeof others/sizeof *others;i++) {
        char copy[256];
        strcpy(copy,others[i].text);
        assert(http_head(copy,strlen(copy),HOST,&ask)==others[i].status && ask.check==others[i].check);
        assert(!strcmp(ask.site,others[i].site) && !strcmp(ask.path,others[i].path));
    }
    char look[]="GET /generate_204 HTTP/1.1\r\nUser-Agent: Phone 1\r\nAccept: text/html,application/xhtml+xml,*/*;q=0.8\r\nHost: site.example\r\n\r\n";
    assert(http_head(look,strlen(look),HOST,&ask)==302 && ask.check && ask.browser && !strcmp(ask.agent,"Phone 1"));
    char plain[]="GET /generate_204 HTTP/1.1\r\nAccept: */*\r\nHost: site.example\r\n\r\n";
    assert(http_head(plain,strlen(plain),HOST,&ask)==302 && ask.check && !ask.browser && !*ask.agent);
    const char *unclear="GET x HTTP/1.1\r\nHost: site.example\r\n\r\n";
    assert(parse(unclear,strlen(unclear),&ask)==400 && !ask.site);
    assert(parse("GET / HTTP/1.1\r\nHost: " HOST "\0\r\n\r\n",37,&ask)==400);
    char big[HEAD_MAX+40];
    memset(big,'a',sizeof big);
    memcpy(big,GET "X: ",strlen(GET "X: "));
    assert(!parse(big,HEAD_MAX-1,&ask) && parse(big,HEAD_MAX,&ask)==431);
    memcpy(big+HEAD_MAX,"\r\n\r\n",4);
    assert(parse(big,HEAD_MAX+4,&ask)==431);
    char many[4096]=GET;
    for (int i=0;i<48;i++) sprintf(many+strlen(many),"H%d: x\r\n",i);
    strcat(many,"\r\n");
    assert(parse(many,strlen(many),&ask)==400);
}

/* Phones behind one router. Which check gets the page and which the answer of its server. */
static void crowd(void)
{
    enum { MINUTE=60000, ANDROID=1, IPHONE };
    int64_t t=1000;
    /* Everybody who joins gets the page, whatever the others did. */
    for (int i=0;i<5;i++) assert(!crowd_passes(1,ANDROID,false,t+i*1000) && !crowd_passes(1,IPHONE,true,t+i*1000));
    assert(!crowd_passes(1,ANDROID,false,t+3*MINUTE) && !crowd_passes(1,ANDROID,false,t+9*MINUTE));
    /* Six ignored it and ask again after ten minutes. Each of them passes, a seventh does not. */
    for (int i=0;i<5;i++) assert(crowd_passes(1,ANDROID,false,t+10*MINUTE+i*1000));
    assert(!crowd_passes(1,ANDROID,false,t+10*MINUTE+5000));
    assert(crowd_passes(1,IPHONE,true,t+10*MINUTE+6000) && !crowd_passes(1,IPHONE,true,t+10*MINUTE+7000));
    assert(crowd_passes(1,ANDROID,false,t+13*MINUTE+1000) && !crowd_passes(1,ANDROID,false,t+13*MINUTE+2000));
    /* After a page everything passes for a moment, only behind this router. */
    crowd_forget();
    assert(!crowd_passes(1,ANDROID,false,t) && !crowd_passes(2,ANDROID,false,t));
    crowd_closed(1,t+MINUTE);
    assert(crowd_passes(1,ANDROID,false,t+MINUTE+1) && crowd_passes(1,IPHONE,true,t+MINUTE+AFTER_PAGE-1));
    assert(!crowd_passes(2,ANDROID,false,t+MINUTE+2) && !crowd_passes(1,ANDROID,false,t+MINUTE+AFTER_PAGE));
    /* The phone that had the page waits no more: only the new one of a moment ago does. */
    assert(!crowd_passes(1,ANDROID,false,t+10*MINUTE));
    assert(crowd_passes(1,ANDROID,false,t+11*MINUTE+AFTER_PAGE) && !crowd_passes(1,ANDROID,false,t+11*MINUTE+AFTER_PAGE));
    /* Too late counts as a new connection. */
    assert(!crowd_passes(3,ANDROID,false,t) && !crowd_passes(3,ANDROID,false,t+LAST+1));
    /* More routers than places: the longest silent one is forgotten, the others stay. */
    crowd_forget();
    for (uint32_t i=0;i<=CROWD_ROUTERS;i++) assert(!crowd_passes(100+i,ANDROID,false,t+i));
    assert(crowd_passes(101,ANDROID,false,t+10*MINUTE) && !crowd_passes(100,ANDROID,false,t+10*MINUTE));
    /* More checks than places. */
    crowd_forget();
    for (int i=0;i<3*CROWD_CHECKS;i++) assert(!crowd_passes(1,ANDROID,false,t+i));
    for (int i=0;i<CROWD_CHECKS;i++) assert(crowd_passes(1,ANDROID,false,t+10*MINUTE));
    assert(!crowd_passes(1,ANDROID,false,t+10*MINUTE));
    crowd_forget();
}

static void codes(void)
{
    char text[GUEST_MOST+1];
    static const struct { const char *typed,*code; } good[]={
        {"K7M4PQ","K7M4PQ"},{"k7m4pq","K7M4PQ"},{" k7m-4pq ","K7M4PQ"},{"0000","0000"},{"00000","00000"},{"ZZZZZZ","ZZZZZZ"},
        {"১২৩৪","1234"},{"৯a০Z","9A0Z"},{"RAHIM","RAHIM"}};
    for (size_t i=0;i<sizeof good/sizeof *good;i++)
        assert(guest_text(guest_number(good[i].typed),text) && !strcmp(text,good[i].code));
    assert(guest_number("0000")!=guest_number("00000"));
    const char *bad[]={"","ABC","ABCDEFG","AB_CD","ABC\n","কখগঘ","১২৩","১২৩\xe0","১২৩\xe0\xa7","     ","AB'--"};
    for (size_t i=0;i<sizeof bad/sizeof *bad;i++) assert(!guest_number(bad[i]));
    /* No other number is a code, so a damaged row is no code. */
    for (sqlite3_int64 n=-3;n<=37*37*37;n+=7) assert(!guest_text(n,text));
    assert(!guest_text(guest_number("ZZZZZZ")*37+1,text) && !guest_text(INT64_MAX,text) && !guest_text(37*37*37*37,text));
    uint8_t mac[6]={2};
    int64_t t=5000;
    for (int i=0;i<ATTEMPTS_EACH;i++) {
        assert(!attempts_spent(mac,t+i));
        attempts_wrong(mac,t+i);
    }
    assert(attempts_spent(mac,t+ATTEMPTS_EACH) && attempts_spent(mac,t+ATTEMPTS_MS-1) && !attempts_spent(mac,t+ATTEMPTS_MS));
    mac[5]=1;
    assert(!attempts_spent(mac,t+9));
    /* New addresses do not help for long. */
    for (int i=ATTEMPTS_EACH;i<ATTEMPTS_ALL;i++) {
        mac[5]=(uint8_t)i;
        assert(!attempts_spent(mac,t+9));
        attempts_wrong(mac,t+9);
    }
    mac[4]=9;
    assert(attempts_spent(mac,t+9) && !attempts_spent(mac,t+9+ATTEMPTS_MS));
}

static void put(const char *text)
{
    FILE *f=fopen("leases","w");
    assert(f && fputs(text,f)>=0 && !fclose(f));
}

static void leases(void)
{
    const uint8_t mac[]={2,0xab,0,0,0,1};
    const uint32_t peer=0x0a17020bu;
    LeaseTable t;
    static const struct { enum Seen seen; const char *text; } cases[]={
        {KNOWN,"200 02:ab:00:00:00:01 10.23.2.11 phone 01:02:ab:00:00:00:01\n"},
        /* Other networks, unlimited leases and names never break the file. */
        {KNOWN,"0 02:ab:00:00:00:01 10.23.2.11 * *\n200 02:cc:00:00:00:09 192.168.1.9 \xe0\xa6\x95 *\n"},
        {KNOWN,"200 02:AB:00:00:00:01 10.23.2.11 * *\nduid 00:01\n200 1 fd00::1 * 00:01\n"},
        /* No lease: an address set by hand, or a restart that emptied the file. */
        {KNOWN,""},{KNOWN,"200 02:ab:00:00:00:02 10.23.2.12 * *\n"},
        {KNOWN,"100 02:ab:00:00:00:01 10.23.2.11 * *\n"},{KNOWN,"100 02:ab:00:00:00:02 10.23.2.11 * *\n"},
        /* Another address of the same device, from before or from another network. */
        {KNOWN,"200 02:ab:00:00:00:01 10.23.2.12 * *\n"},
        {KNOWN,"200 02:ab:00:00:00:01 10.23.2.11 * *\n300 02:ab:00:00:00:01 10.23.2.12 * *\n"},
        {KNOWN,"200 02:ab:00:00:00:01 10.23.2.11 * *\n300 02:ab:00:00:00:01 192.168.1.4 * *\n"},
        /* The address belongs to another device now. */
        {STRANGER,"200 02:ab:00:00:00:02 10.23.2.11 * *\n"},{STRANGER,"0 02:ab:00:00:00:02 10.23.2.11 * *\n"},
        {STRANGER,"200 02:ab:00:00:00:01 10.23.2.11 * *\n300 02:ab:00:00:00:02 10.23.2.11 * *\n"},
        {STRANGER,"200 06-02:ab:00:00:00:01 10.23.2.11 * *\n"},
        {UNCERTAIN,"200 02:ab:00:00:00:01 10.23.2.11 * *"},{UNCERTAIN,"garbage\n"},
        {UNCERTAIN,"-1 02:ab:00:00:00:01 10.23.2.11 * *\n"},
        {UNCERTAIN,"200 02:ab:00:00:00:01 10.23.2.11 * *\n200 02:ab:00:00:00:02 10.23.2.999 * *\n"}
    };
    for (size_t i=0;i<sizeof cases/sizeof *cases;i++) {
        put(cases[i].text);
        assert(leases_for("leases",peer,mac,100,&t)==cases[i].seen);
        assert(t.count==(cases[i].seen==KNOWN) && (!t.count || lease_lookup(&t,mac,100)->address==peer));
    }
    /* More customers than the lease table holds must not hide this one. */
    FILE *f=fopen("leases","w");
    assert(f);
    for (int i=2;i<250;i++) fprintf(f,"200 02:ab:00:00:00:%02x 10.23.2.%d * *\n",i==11 ? 1 : i+16,i);
    assert(!fclose(f) && leases_for("leases",peer,mac,100,&t)==KNOWN);
    /* No single device has such a link address. */
    assert(leases_for("leases",peer,(uint8_t[6]){0},100,&t)==STRANGER && leases_for("leases",peer,(uint8_t[6]){3},100,&t)==STRANGER);
    put("200 02:ab:00:00:00:01 10.23.2.11 * *\n");
    assert(!chmod("leases",0666) && leases_for("leases",peer,mac,100,&t)==UNCERTAIN);
    assert(!chmod("leases",0644) && !link("leases","second") &&
           leases_for("leases",peer,mac,100,&t)==UNCERTAIN && !unlink("second"));
    assert(!symlink("leases","link") && leases_for("link",peer,mac,100,&t)==UNCERTAIN);
    assert(leases_for("missing",peer,mac,100,&t)==UNCERTAIN);
    uint8_t seen[6];
    assert(neighbour(1,0x7f000009u,seen)!=KNOWN && neighbour(9999,peer,seen)!=KNOWN);
}

static void guards(void)
{
    int fd=store_guard(0);
    assert(fd>=0 && store_guard(40)<0);
    int pipes[2];
    char ready;
    assert(!close(fd) && !pipe(pipes));
    pid_t pid=fork();
    if (!pid) {
        fd=store_guard(0);
        if (fd<0 || write(pipes[1],"x",1)!=1) _exit(1);
        usleep(100000);
        _exit(0);
    }
    assert(read(pipes[0],&ready,1)==1 && store_guard(0)<0);
    /* The lock ends with its holder, so a crash cannot leave it behind. */
    fd=store_guard(3000);
    int status;
    assert(fd>=0 && !close(fd) && waitpid(pid,&status,0)==pid && !status);
    assert(!chmod(".guard",0644) && store_guard(0)<0 && !unlink(".guard"));
    assert(!symlink("leases",".guard") && store_guard(0)<0 && !unlink(".guard"));
}

#define AUTHOR "<a href=\"https://devtanvirul.com/\" rel=\"noopener noreferrer\">devtanvirul.com</a></footer>"

static void page(void)
{
    Notice n={.access=ALLOW_GRACE,.pending=true,.fee=500,.bill=500,.name="<রিমা>"};
    PortalPrefs p={"Kahaf OS","","","ক","খ","গ","ঘ",false,"<b>নতুন","{name}\n&",10,NULL,NULL};
    char *text[2]={0};
    size_t size;
    const char *token="0123456789abcdef0123456789abcdef";
    for (int i=0;i<2;i++) {
        FILE *f=open_memstream(text+i,&size);
        assert(f && !portal_render_page(f,&n,&p,i ? PAGE_OPEN : PAGE_PREVIEW,i ? token : NULL) && !fclose(f));
        /* The panel previews this page, so only the portal may ask for a refresh. */
        assert(!strcasestr(text[i],"refresh"));
        assert(strstr(text[i],":root{--air:url(/look/sky-") && strstr(text[i],"<figure class='sky"));
    }
    /* A page that stays folds what the bill is made of. The amount itself is always in sight. */
    for (int i=0;i<2;i++) assert(strstr(text[i],"৳500</strong></section><details><summary>বিলের হিসাব দেখুন</summary><dl><dt>") &&
        strstr(text[i],"</dl></details></article>"));
    assert(!strstr(text[0],"<form") && strstr(text[0],"form-action 'none'") && strstr(text[0],"no-referrer"));
    assert(strstr(text[1],"action=/ack") && strstr(text[1],token) && strstr(text[1],"form-action 'self'") &&
           strstr(text[1],"content=same-origin") && !strstr(text[1],"<রিমা>"));
    assert(portal_render_page(stdout,&n,&p,PAGE_OPEN,"short")==BAD_INPUT &&
           portal_render_page(stdout,&n,&p,PAGE_OPEN,"0123456789abcdef0123456789abcde>")==BAD_INPUT);
    assert(!strstr(text[0],"বুঝেছি") && !strstr(text[0],"<div") && strstr(text[0],AUTHOR) && strstr(text[1],AUTHOR));
    free(text[0]);
    free(text[1]);
    /* The reminder counts down without a script. Its button works on every connection, read before or not. */
    p.seconds=12;
    for (int i=0;i<2;i++) {
        FILE *f=open_memstream(text+i,&size);
        assert(f && !portal_render_page(f,&n,&p,PAGE_TIMED,i ? token : NULL) && !fclose(f));
        assert(strstr(text[i],"<i>১২<br>১১<br>১০<br>") && strstr(text[i],"<br>২<br>১</i></u> সেকেন্ড পরে বন্ধ হবে") &&
               strstr(text[i],"animation:n 11s steps(11) forwards") && strstr(text[i],"<a class=info href=/bill><svg ") && strstr(text[i],"</svg>বিল পরিশোধের তথ্য</a>") &&
               strstr(text[i],"বুঝেছি") && strstr(text[i],AUTHOR) && !strstr(text[i],"<script") && !strstr(text[i],"<details"));
    }
    assert(strstr(text[0],"<a class=ok href=/done>") && !strstr(text[0],"<form") && strstr(text[1],"action=/ack"));
    free(text[0]);
    free(text[1]);
    n.access=NOTICE_ONLY;
    assert(portal_render_page(stdout,&n,&p,PAGE_TIMED,NULL)==BAD_INPUT);
    for (int i=0;i<2;i++) {
        FILE *f=open_memstream(text+i,&size);
        assert(f && !portal_render_done(f,&p,i) && !fclose(f));
        assert(strstr(text[i],"<h1>ইন্টারনেট চালু আছে, এই পাতাটি বন্ধ করতে পারেন।</h1>") &&
               !strstr(text[i],"<script") && !strcasestr(text[i],"refresh") && !strstr(text[i],"৳") &&
               !strstr(text[i],"href=/bill")==!i && strstr(text[i],AUTHOR));
    }
    p.seconds=4;
    assert(portal_render_done(stdout,&p,false)==BAD_INPUT);
    p.seconds=10;
    free(text[0]);
    free(text[1]);
    /* Nothing is due: no bill and no number to pay to, whatever the account holds. */
    n.access=ALLOW;
    for (int i=0;i<2;i++) {
        FILE *f=open_memstream(text+i,&size);
        n.fee=i ? 0 : 500;
        assert(f && !portal_render_on(f,&n,&p,false) && !fclose(f));
        assert(strstr(text[i],"<h1>ইন্টারনেট চালু আছে</h1>") && strstr(text[i],"&lt;রিমা&gt;") && !strstr(text[i],"<রিমা>") &&
               !strstr(text[i],"৳") && !strstr(text[i],"href=/bill") && !strstr(text[i],"<script") &&
               !strcasestr(text[i],"refresh") && strstr(text[i],AUTHOR));
    }
    assert(strstr(text[0],"সক্রিয়") && strstr(text[1],"ফ্রি"));
    n.access=ALLOW_GRACE;
    assert(portal_render_on(stdout,&n,&p,false)==BAD_INPUT);
    n.access=DENY;
    n.fee=500;
    free(text[0]);
    free(text[1]);
    /* A device without internet: own words for a new one, fixed ones for a blocked one, never a bill. */
    for (int i=0;i<2;i++) {
        FILE *f=open_memstream(text+i,&size);
        p.support=i ? "+৮৮০ (১৭)-০১" : "";
        const uint8_t mac[2][6]={{0xa6,0x3f,0x12,0x9b,0x44,0xe0},{0x04,0x3f,0x12,0x9b,0x44,0xe0}};
        assert(f && !portal_render_off(f,&p,i ? &n : NULL,mac[i],GUEST_NONE) && !fclose(f));
        assert(strstr(text[i],"<svg class=state") && strstr(text[i],AUTHOR) && !strcasestr(text[i],"refresh") && !strstr(text[i],"<b>ন") &&
               !strstr(text[i],"৳") && !strstr(text[i],"<script"));
    }
    assert(strstr(text[0],"<h1>&lt;b&gt;নতুন</h1><p>{name}\n&amp;</p>") && !strstr(text[0],"tel:"));
    assert(strstr(text[1],"<h1>সংযোগ বন্ধ আছে</h1>") && !strstr(text[1],"নতুন") &&
           strstr(text[1],"<strong>+৮৮০ (১৭)-০১</strong>") && strstr(text[1],"\"tel:+8801701\""));
    assert(strstr(text[0],"<div class=private>আপনার ডিভাইসের MAC<code>A6:3F:12:9B:44:E0</code><b>Private MAC</b></div>"));
    assert(strstr(text[1],"<div>আপনার ডিভাইসের MAC<code>04:3F:12:9B:44:E0</code><b>Device MAC</b></div><section>"));
    free(text[0]);
    p.support="";
    FILE *f=open_memstream(text,&size);
    assert(f && !portal_render_off(f,&p,NULL,NULL,GUEST_NONE) && !fclose(f) && !strstr(text[0],"<code>") && !strstr(text[0],"MAC<"));
    free(text[0]);
    f=open_memstream(text,&size);
    assert(f && !portal_render_note(f,NULL,W_NOWHERE,W_NOWHERE_TEXT) && !fclose(f) && strstr(text[0],"<title>পাতাটি পাওয়া যায়নি</title>") &&
           strstr(text[0],"<h1>পাতাটি পাওয়া যায়নি</h1><p>ঠিকানাটি সঠিক নয়।</p></article><a href=/>") && strstr(text[0],AUTHOR) && !strcasestr(text[0],"refresh"));
    free(text[0]);
    /* The way for guests, only on the page of a new device. */
    n.access=DENY;
    assert(portal_render_off(stdout,&p,&n,NULL,GUEST_LINK)==BAD_INPUT);
    static const char *const why[]={[GUEST_LINK]="",[GUEST_FIELD]="",[GUEST_WRONG]="মেলেনি",[GUEST_FULL]="যোগ করা যাবে না",[GUEST_WAIT]="১০ মিনিট"};
    for (enum GuestView v=GUEST_LINK;v<=GUEST_WAIT;v++) {
        f=open_memstream(text,&size);
        assert(f && !portal_render_off(f,&p,NULL,NULL,v) && !fclose(f));
        assert(strstr(text[0],"href=/guest#guest>") && strstr(text[0],"আপনি কি গেস্ট?") && !strstr(text[0],"<script"));
        assert(!strstr(text[0],"action=/guest")==(v==GUEST_LINK) && !strstr(text[0],"role=alert")==(v<=GUEST_FIELD) &&
               strstr(text[0],why[v]) && !strcasestr(text[0],"refresh"));
        assert(v==GUEST_LINK || strstr(text[0],"line-height:1.5}button{margin-top:14px}</style>"));
        free(text[0]);
    }
    n.access=ALLOW;
    f=open_memstream(text,&size);
    assert(f && !portal_render_on(f,&n,&p,true) && !fclose(f) && strstr(text[0],"<h1>স্বাগতম! ইন্টারনেট চালু হয়েছে</h1>"));
    p.support="javascript:1";
    assert(portal_render_off(stdout,&p,NULL,NULL,GUEST_NONE)==BAD_INPUT);
    free(text[0]);
    free(text[1]);
}

static char *drawn(int rc,FILE *f,char **text)
{
    assert(!rc && !fclose(f));
    assert(!strstr(*text,"<script") && !strstr(*text,"Kahaf") && !strstr(*text,"<img") && strstr(*text,AUTHOR) && !strcasestr(*text,"refresh"));
    return *text;
}

/* The payment QR, and what a customer says about a payment. */
static void payments(void)
{
    static PayQr q,back;
    unsigned char raw[PAYQR_BYTES];
    q=(PayQr){.shown=QR_ON|QR_GRACE|QR_EXPIRED,.open=OPEN_ON|OPEN_BKASH|OPEN_WHATSAPP,.pace=128,.side=21,.name="Tanvir <Net>"};
    q.bits[0]=0xa0; /* 1 0 1 in the first row */
    q.bits[55]=0x80; /* the last module */
    assert(payqr_read(&back) && !back.shown && !back.open && back.pace==128);
    assert(!payqr_save(&q) && payqr_read(&back) && !memcmp(back.bits,q.bits,sizeof q.bits) && !strcmp(back.name,q.name) && back.open==q.open);
    assert(payqr_dark(&q,0,0) && !payqr_dark(&q,1,0) && payqr_dark(&q,2,0) && payqr_dark(&q,20,20));
    static const struct { size_t at; unsigned char value; } broken[]={{0,8},{1,16},{3,100},{4,22},{4,20},{4,101},{4,0},{5+120+55,0x81},
        {5+120+56,1},{5+119,'x'},{5+120+1177,'a'},{5+120+1177+5,'.'}};
    for (size_t i=0;i<sizeof broken/sizeof *broken;i++) {
        payqr_encode(&q,raw);
        assert(payqr_decode(raw,&back));
        raw[broken[i].at]=broken[i].value;
        assert(!payqr_decode(raw,&back));
    }
    static const char *const hosts[]={"a.b","1.2.3.4","bank.example.","-a.example","A.example","a..example","x.example\n","x.example\n\ny.example","a b.example","*.example.com","x.example;drop"};
    PayQr other=q;
    for (size_t i=0;i<sizeof hosts/sizeof *hosts;i++) { strcpy(other.hosts,hosts[i]); assert(payqr_save(&other)==BAD_INPUT); }
    strcpy(other.hosts,"x-1.example\nbkash.com.bd");
    assert(!payqr_save(&other) && payqr_read(&back) && !strcmp(back.hosts,other.hosts));
    assert(!chmod("payqr",0644) && !payqr_read(&back) && !back.shown && !unlink("payqr"));

    Notice n={.access=NOTICE_ONLY,.fee=500,.bill=617,.extra=117,.extra_days=7,.name="রিমা",.revision=3,.end=20270115};
    PortalPrefs p={"Kahaf OS","01700000000","{bill}","ক","খ","গ","ঘ",false,"নতুন","খ",10,&q,NULL};
    char *text;
    size_t size;
    FILE *f=open_memstream(&text,&size);
    drawn(portal_render_page(f,&n,&p,PAGE_OPEN,NULL),f,&text);
    assert(strstr(text,"<svg class=qr viewBox='-4 -4 29 29'") && strstr(text,"d='M0 0.5h1m1 0h1M20 20.5h1'") && strstr(text,"প্রাপক: <b>Tanvir &lt;Net&gt;</b>") &&
           strstr(text,"যেকোনো ব্যাংকের অ্যাপে QR স্ক্যান খুলুন") && strstr(text,"৳617 লিখে টাকা পাঠান") && strstr(text,"href=/paid>") &&
           /* What stays open works without a word about it. */
           !strstr(text,"মেয়াদ শেষেও এগুলো খোলা") && !strstr(text,"<i>বিকাশ</i>") && strstr(text,"<figure class='sky off'") && strstr(text,"whatsapp://send?phone=8801700000000\"") &&
           strstr(text,"tel:01700000000") && strstr(text,"<title>ইন্টারনেট</title>"));
    free(text);
    n.spent=true;
    f=open_memstream(&text,&size);
    drawn(portal_render_page(f,&n,&p,PAGE_OPEN,NULL),f,&text);
    assert(strstr(text,"class=qr") && !strstr(text,"href=/paid"));
    free(text);
    n.spent=false;
    /* Switched off for this page, or no code: the page as before. */
    for (int i=0;i<3;i++) {
        PayQr off=q;
        if (!i) off.shown=QR_ON|QR_GRACE; else if (i==1) off.side=0; else off.shown=QR_GRACE|QR_EXPIRED;
        p.qr=&off;
        assert(!portal_pays(&p,n.access));
        f=open_memstream(&text,&size);
        drawn(portal_render_page(f,&n,&p,PAGE_OPEN,NULL),f,&text);
        assert(!strstr(text,"class=qr") && !strstr(text,"/paid") && strstr(text,"বিল পরিশোধের তথ্য"));
        free(text);
    }
    p.qr=&q;
    p.brand="রহিম নেট";
    n.access=ALLOW_GRACE;
    f=open_memstream(&text,&size);
    drawn(portal_render_page(f,&n,&p,PAGE_TIMED,NULL),f,&text);
    assert(strstr(text,"href=/bill>") && strstr(text,"QR দিয়ে বিল দিন") && !strstr(text,"class=qr") && strstr(text,"<title>রহিম নেট</title>"));
    free(text);
    /* The fields keep what was typed, as text only. */
    Typed typed={.name="<b>\"x\"",.amount="5<",.last="12",.tx="\"T",.method=3};
    f=open_memstream(&text,&size);
    drawn(portal_render_tell(f,&n,&p,&typed,W_NO_LAST),f,&text);
    assert(strstr(text,"action=/paid") && strstr(text,"value=\"&lt;b&gt;&quot;x&quot;\"") && strstr(text,"role=alert>নম্বরের শেষ ৪টি সংখ্যা লিখুন।<") && strstr(text,"৳617"));
    free(text);
    Claim c={.owner=7,.revision=3,.amount=500,.at=1798460040,.day=20261228,.state=CLAIM_WAITS,.name="করিম <x>",.last="4821"};
    for (enum ClaimView v=CLAIM_LOOKING;v<=CLAIM_MISSED;v++) {
        n.access=v==CLAIM_FOUND ? ALLOW : NOTICE_ONLY;
        f=open_memstream(&text,&size);
        drawn(portal_render_claim(f,&n,&p,&c,v),f,&text);
        assert(!strstr(text,"<x>") && (v==CLAIM_FOUND ? strstr(text,"15/01/2027")!=NULL : strstr(text,"4821") && strstr(text,"৳500") && strstr(text,"PM")));
        free(text);
    }
    n.access=ALLOW;
    assert(portal_render_claim(stdout,&n,&p,&c,CLAIM_LOOKING)==BAD_INPUT && portal_render_tell(stdout,&n,&p,NULL,W_NONE)==BAD_INPUT);

    /* One question for each customer, settled by any change of the account. */
    Claim got;
    assert(claim_read(7,&got)==MISSING && !claim_add(&c) && !claim_read(7,&got) && claim_open(&got,3) && !claim_open(&got,4));
    assert(!strcmp(got.name,c.name) && !strcmp(got.last,"4821") && got.amount==500 && got.at==c.at);
    Claim next=c;
    next.amount=1; next.at++;
    assert(claim_add(&next)==EXISTS && !claim_read(7,&got) && got.amount==500);
    assert(claim_refuse(7,3,c.at+9,c.day)==STALE && claim_refuse(8,3,c.at,c.day)==MISSING);
    for (int i=0;i<CLAIM_REFUSALS;i++) {
        next.at=c.at+i;
        assert(i==0 || !claim_add(&next));
        assert(!claim_read(7,&got) && !claim_spent(&got,c.day) && !claim_refuse(7,3,got.at,c.day));
        assert(!claim_read(7,&got) && got.state==CLAIM_REFUSED && got.refusals==i+1);
    }
    assert(claim_spent(&got,c.day) && !claim_spent(&got,c.day+1) && claim_add(&next)==RANGE_ERROR);
    next.day++;
    assert(!claim_add(&next) && claim_refuse(7,3,next.at,next.day)==OK && !claim_read(7,&got) && got.refusals==1);
    static const struct { const char *name,*last; int64_t amount; } bad[]={{"","1234",1},{"x","123",1},{"x","12a4",1},{"x","1234",0},{"x\n","1234",1},{"x","1234",CLAIM_MOST+1LL}};
    for (size_t i=0;i<sizeof bad/sizeof *bad;i++) {
        Claim wrong=c;
        strcpy(wrong.name,bad[i].name); strcpy(wrong.last,bad[i].last); wrong.amount=bad[i].amount;
        assert(claim_add(&wrong)==BAD_INPUT);
    }
    /* A bounded file, in order, without rows of last month. */
    for (int i=1;i<=CLAIMS_MAX+3;i++) { next=c; next.owner=1000-i; next.at=c.at+i; assert(!claim_add(&next)); }
    int rows=0;
    int64_t last=0;
    while (!claim_next(last,&got)) { assert(got.owner>last); last=got.owner; rows++; }
    assert(rows==CLAIMS_MAX && claim_read(7,&got)==MISSING);
    next=c; next.at+=(CLAIM_DAYS+1)*86400LL;
    assert(!claim_add(&next) && claim_next(7,&got)==MISSING);
    assert(!truncate("payclaims",50) && claim_read(7,&got)==MISSING && !claim_add(&c) && !claim_read(7,&got) && !unlink("payclaims"));
    puts("PASS payment QR, its settings, fields for a payment, one question for each customer and a bounded file");
}

int main(int argc,char **argv)
{
    assert(!strcmp(sky_name(0),sky_name(5)) && !strcmp(sky_name(5),sky_name(19)));
    assert(!strcmp(sky_name(6),sky_name(15)) && !strcmp(sky_name(16),sky_name(18)));
    assert(strcmp(sky_name(5),sky_name(6)) && strcmp(sky_name(15),sky_name(16)) && strcmp(sky_name(18),sky_name(19)));
    assert(argc==2 && !chdir(argv[1]));
    umask(022);
    requests();
    leases();
    crowd();
    codes();
    guards();
    page();
    payments();
    assert(!clock_trusted());
    puts("PASS portal requests, lease evidence, restore guard, acknowledgment form, page without internet and unset clock");
}
