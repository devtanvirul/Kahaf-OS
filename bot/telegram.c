#define _GNU_SOURCE
#include "telegram.h"
#include <errno.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <openssl/crypto.h>
#include <openssl/err.h>
#include <openssl/ssl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#ifndef BOT_HOST
#define BOT_HOST "api.telegram.org"
#define BOT_PORT "443"
#define BOT_ROOTS "/etc/ssl/certs/ca-certificates.crt"
#endif
enum { HEAD_MOST=8192, CONNECT_SECONDS=8 };

static SSL_CTX *ctx;
static SSL *tls;
static int line=-1;
static char secret[96],*answer;

static long long now(void)
{
    struct timespec t;
    return clock_gettime(CLOCK_MONOTONIC,&t) ? 0 : t.tv_sec;
}

bool telegram_start(void)
{
    if (ctx) return true;
    if (!answer && !(answer=malloc(HEAD_MOST+REPLY_MOST+1))) return false;
    SSL_CTX *c=SSL_CTX_new(TLS_client_method());
    if (!c) return false;
    SSL_CTX_set_verify(c,SSL_VERIFY_PEER,NULL);
    SSL_CTX_set_mode(c,SSL_MODE_AUTO_RETRY|SSL_MODE_RELEASE_BUFFERS);
    if (SSL_CTX_set_min_proto_version(c,TLS1_2_VERSION)!=1 || SSL_CTX_load_verify_locations(c,BOT_ROOTS,NULL)!=1) {
        SSL_CTX_free(c);
        ERR_clear_error();
        return false;
    }
    ctx=c;
    return true;
}

void telegram_close(void)
{
    if (tls) SSL_free(tls);
    if (line>=0) close(line);
    tls=NULL;
    line=-1;
    ERR_clear_error();
}

void telegram_token(const char *token)
{
    telegram_close();
    OPENSSL_cleanse(secret,sizeof secret);
    snprintf(secret,sizeof secret,"%s",token);
}

/* Reading gives up every second, so that somebody can look at the time. */
static bool patience(int fd,int seconds)
{
    struct timeval t={.tv_sec=seconds};
    return !setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&t,sizeof t) && !setsockopt(fd,SOL_SOCKET,SO_SNDTIMEO,&t,sizeof t);
}

static bool dial(void)
{
    struct addrinfo hint={.ai_family=AF_UNSPEC,.ai_socktype=SOCK_STREAM},*all,*a;
    if (getaddrinfo(BOT_HOST,BOT_PORT,&hint,&all)) return false;
    for (a=all;a;a=a->ai_next) {
        line=socket(a->ai_family,a->ai_socktype|SOCK_CLOEXEC,a->ai_protocol);
        if (line<0) continue;
        /* Head and body go out as two parts. Without this the second one waits. */
        int one=1;
        (void)setsockopt(line,IPPROTO_TCP,TCP_NODELAY,&one,sizeof one);
        if (patience(line,CONNECT_SECONDS) && !connect(line,a->ai_addr,a->ai_addrlen)) break;
        close(line);
        line=-1;
    }
    freeaddrinfo(all);
    if (line<0) return false;
    if ((tls=SSL_new(ctx)) && SSL_set_tlsext_host_name(tls,BOT_HOST) && SSL_set1_host(tls,BOT_HOST) &&
        SSL_set_fd(tls,line) && SSL_connect(tls)==1 && SSL_get_verify_result(tls)==X509_V_OK && patience(line,1)) return true;
    telegram_close();
    return false;
}

static bool give(const char *data,size_t n,long long until)
{
    while (n) {
        ERR_clear_error();
        errno=0;
        int k=SSL_write(tls,data,n>16384 ? 16384 : (int)n);
        if (k>0) {
            data+=k;
            n-=(size_t)k;
            continue;
        }
        int why=SSL_get_error(tls,k);
        if ((why!=SSL_ERROR_WANT_READ && why!=SSL_ERROR_WANT_WRITE) || now()>=until) return false;
    }
    return true;
}

/* How many bytes arrived, 0 without any. */
static size_t take(char *out,size_t most,long long until,Interrupt stop)
{
    for (;;) {
        ERR_clear_error();
        errno=0;
        int k=SSL_read(tls,out,most>16384 ? 16384 : (int)most);
        if (k>0) return (size_t)k;
        int why=SSL_get_error(tls,k);
        if ((why!=SSL_ERROR_WANT_READ && why!=SSL_ERROR_WANT_WRITE) || now()>=until || (stop && stop())) return 0;
    }
}

static const char *header(const char *head,const char *name)
{
    const char *p=strcasestr(head,name);
    return p ? p+strlen(name)+strspn(p+strlen(name)," \t") : NULL;
}

/* 0: nothing came, so the request may be sent again on a new connection. */
static int once(const char *head,const char *body,long long until,Interrupt stop,const char **reply,bool *silent)
{
    size_t have=0;
    char *rest=NULL;
    *silent=true;
    if (!give(head,strlen(head),until) || !give(body,strlen(body),until)) return 0;
    while (!rest) {
        size_t n=have<HEAD_MOST ? take(answer+have,HEAD_MOST-have,until,stop) : 0;
        if (!n) return 0;
        *silent=false;
        have+=n;
        answer[have]=0;
        if (memchr(answer,0,have)) return 0;
        rest=strstr(answer,"\r\n\r\n");
    }
    rest[2]=0;
    rest+=4;
    int status=0;
    const char *size=header(answer,"\r\nContent-Length:"),*end=header(answer,"\r\nConnection:");
    if (strncmp(answer,"HTTP/1.1 ",9) || (status=atoi(answer+9))<200 || status>599 || !size || *size<'0' || *size>'9' ||
        header(answer,"\r\nTransfer-Encoding:")) return 0;
    size_t total=strtoul(size,NULL,10),got=have-(size_t)(rest-answer);
    if (total>REPLY_MOST || got>total) return 0;
    while (got<total) {
        size_t n=take(rest+got,total-got,until,stop);
        if (!n) return 0;
        got+=n;
    }
    rest[total]=0;
    if (memchr(rest,0,total)) return 0;
    *reply=rest;
    if (end && !strncasecmp(end,"close",5)) telegram_close();
    return status;
}

int telegram_call(const char *method,const char *body,int seconds,Interrupt stop,const char **reply)
{
    char head[400];
    *reply="";
    if (!ctx || !*secret) return 0;
    int n=snprintf(head,sizeof head,"POST /bot%s/%s HTTP/1.1\r\nHost: " BOT_HOST "\r\nContent-Type: application/json\r\n"
        "Content-Length: %zu\r\n\r\n",secret,method,strlen(body)),status=0;
    if (n<0 || n>=(int)sizeof head) return 0;
    long long until=now()+seconds;
    for (int i=0;i<2 && !status;i++) {
        /* The far side may have closed a connection that was kept. */
        bool fresh=!tls,silent=false;
        if (fresh && !dial()) break;
        status=once(head,body,until,stop,reply,&silent);
        if (!status) telegram_close();
        if (fresh || !silent || now()>=until || (stop && stop())) break;
    }
    OPENSSL_cleanse(head,sizeof head);
    return status;
}
