/* Sends the sealed file to the owner's own script in Google Apps Script, which
 * puts it into the owner's Drive. Two names and no other are ever spoken to:
 * the script takes the file at the first and its answer is read at the second. */
#define _GNU_SOURCE
#include "drive.h"
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <openssl/evp.h>
#include <openssl/ssl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#ifndef DRIVE_HOST
#define DRIVE_HOST "script.google.com"
#define DRIVE_ANSWERS "script.googleusercontent.com"
#define DRIVE_PORT "443"
#define DRIVE_ROOTS "/etc/ssl/certs/ca-certificates.crt"
#endif
#define START "https://" DRIVE_HOST "/"
#define THERE "https://" DRIVE_ANSWERS "/"
enum { ANSWER=65536, CHUNK=48*1024, PATIENCE=90 };

/* Like https://script.google.com/macros/s/NAME/exec */
bool url_valid(const char *url)
{
    size_t n=strlen(url),start=strlen(START);
    if (n>=URL_MOST || n<start+20 || strncmp(url,START,start) || strcmp(url+n-5,"/exec") || strstr(url,"..")) return false;
    const char *path=url+start;
    return (!strncmp(path,"macros/s/",9) || !strncmp(path,"a/macros/",9)) &&
        strspn(path,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-./")==strlen(path);
}

typedef struct { SSL *tls; int fd; enum Trouble trouble; } Line;

static Line dial(SSL_CTX *ctx,const char *host)
{
    Line l={.fd=-1,.trouble=NO_NET};
    struct addrinfo hint={.ai_family=AF_UNSPEC,.ai_socktype=SOCK_STREAM},*all,*a;
    struct timeval t={.tv_sec=PATIENCE},quick={.tv_sec=10};
    if (getaddrinfo(host,DRIVE_PORT,&hint,&all)) return l;
    for (a=all;a;a=a->ai_next) {
        l.fd=socket(a->ai_family,a->ai_socktype|SOCK_CLOEXEC,a->ai_protocol);
        if (l.fd<0) continue;
        if (!setsockopt(l.fd,SOL_SOCKET,SO_SNDTIMEO,&quick,sizeof quick) && !connect(l.fd,a->ai_addr,a->ai_addrlen) &&
            !setsockopt(l.fd,SOL_SOCKET,SO_SNDTIMEO,&t,sizeof t) && !setsockopt(l.fd,SOL_SOCKET,SO_RCVTIMEO,&t,sizeof t)) break;
        close(l.fd);
        l.fd=-1;
    }
    freeaddrinfo(all);
    if (l.fd<0) return l;
    l.tls=SSL_new(ctx);
    if (l.tls && SSL_set_tlsext_host_name(l.tls,host) && SSL_set1_host(l.tls,host) && SSL_set_fd(l.tls,l.fd)) {
        if (SSL_connect(l.tls)==1 && SSL_get_verify_result(l.tls)==X509_V_OK) l.trouble=FINE;
        else if (SSL_get_verify_result(l.tls)!=X509_V_OK) l.trouble=NO_TRUST;
    }
    return l;
}

static void hang_up(Line *l)
{
    SSL_free(l->tls);
    if (l->fd>=0) close(l->fd);
}

static bool give(Line *l,const void *data,size_t n)
{
    return !n || SSL_write(l->tls,data,(int)n)==(int)n;
}

static char *header(char *head,const char *name)
{
    char *p=strcasestr(head,name);
    if (!p) return NULL;
    p+=strlen(name);
    return p+strspn(p," \t");
}

/* The chunks of a body become one text. */
static bool join(char *body)
{
    char *to=body,*end;
    for (char *from=body;;) {
        unsigned long n=strtoul(from,&end,16);
        if (end==from || !(from=strstr(end,"\r\n"))) return false;
        from+=2;
        if (!n) break;
        if (strlen(from)<n+2) return false;
        memmove(to,from,n);
        to+=n;
        from+=n+2;
    }
    *to=0;
    return true;
}

/* Whole answer, as far as it fits. We asked the other side to close. */
static int answer(Line *l,char *text,char **body,char *next)
{
    size_t have=0;
    for (int n;have<ANSWER && (n=SSL_read(l->tls,text+have,(int)(ANSWER-have)))>0;) have+=(size_t)n;
    text[have]=0;
    *next=0;
    int status=0;
    if (strlen(text)!=have || sscanf(text,"HTTP/1.%*d %d",&status)!=1 || !(*body=strstr(text,"\r\n\r\n"))) return 0;
    (*body)[2]=0;
    *body+=4;
    char *to=header(text,"\r\nLocation:"),*way=header(text,"\r\nTransfer-Encoding:");
    if (to && strcspn(to,"\r\n")<4096) {
        memcpy(next,to,strcspn(to,"\r\n"));
        next[strcspn(to,"\r\n")]=0;
    }
    return way && !strncasecmp(way,"chunked",7) && !join(*body) ? 0 : status;
}

static bool digest(int fd,char hex[65],size_t *size)
{
    unsigned char part[8192],sum[32];
    unsigned length=0;
    ssize_t n;
    EVP_MD_CTX *c=EVP_MD_CTX_new();
    bool ok=c && EVP_DigestInit_ex(c,EVP_sha256(),NULL)==1;
    *size=0;
    while (ok && (n=read(fd,part,sizeof part))) {
        ok=n>0 && EVP_DigestUpdate(c,part,(size_t)n)==1;
        if (ok) *size+=(size_t)n;
    }
    ok=ok && EVP_DigestFinal_ex(c,sum,&length)==1 && length==32;
    EVP_MD_CTX_free(c);
    for (int i=0;ok && i<32;i++) sprintf(hex+i*2,"%02x",sum[i]);
    return ok && !lseek(fd,0,SEEK_SET);
}

static bool upload(Line *l,int fd,const char *head,const char *first)
{
    unsigned char part[CHUNK];
    static unsigned char text[CHUNK/3*4+1];
    if (!give(l,head,strlen(head)) || !give(l,first,strlen(first))) return false;
    for (;;) {
        /* Whole chunks, so that only the last one has padding. */
        size_t have=0;
        ssize_t n=0;
        while (have<sizeof part && (n=read(fd,part+have,sizeof part-have))>0) have+=(size_t)n;
        if (n<0) return false;
        if (!have) return true;
        if (!give(l,text,(size_t)EVP_EncodeBlock(text,part,(int)have))) return false;
    }
}

enum Trouble post(const char *url,const char *key,int64_t made)
{
    char hex[65],name[40],first[300],head[900],ask[4700];
    static char text[ANSWER+1],next[4096];
    char *body=NULL;
    struct tm day;
    /* Dhaka is six hours ahead the whole year. */
    time_t local=(time_t)made+6*3600;
    size_t size=0;
    int fd=open(SEALED,O_RDONLY|O_NOFOLLOW|O_CLOEXEC);
    if (fd<0 || !url_valid(url) || !gmtime_r(&local,&day) || !strftime(name,sizeof name,"kahaf-os-%Y-%m-%d-%H%M%S.kahafos",&day) || !digest(fd,hex,&size)) return FAILED;
    /* Another user took over here, who cannot read the system's own settings. */
    SSL_CTX *ctx=SSL_CTX_new(TLS_client_method());
    if (!ctx || SSL_CTX_set_min_proto_version(ctx,TLS1_2_VERSION)!=1 || SSL_CTX_load_verify_locations(ctx,DRIVE_ROOTS,NULL)!=1) return FAILED;
    SSL_CTX_set_verify(ctx,SSL_VERIFY_PEER,NULL);
    SSL_CTX_set_mode(ctx,SSL_MODE_AUTO_RETRY);
    snprintf(first,sizeof first,"%s\n%s\n%s\n",key,name,hex);
    snprintf(head,sizeof head,"POST %s HTTP/1.1\r\nHost: " DRIVE_HOST "\r\nUser-Agent: kahaf-os\r\nContent-Type: text/plain\r\nContent-Length: %zu\r\nConnection: close\r\n\r\n",
             url+strlen(START)-1,strlen(first)+(size+2)/3*4);
    Line l=dial(ctx,DRIVE_HOST);
    enum Trouble rc=l.trouble;
    int status=0;
    if (!rc) {
        /* A refusal can come before the whole file is sent. */
        bool sent=upload(&l,fd,head,first);
        status=answer(&l,text,&body,next);
        if (!sent && !status) rc=NO_NET;
    }
    hang_up(&l);
    /* The script has run by now. What it said is at the other name. */
    for (int i=0;!rc && status>=300 && status<400 && i<3;i++) {
        if (strncmp(next,THERE,strlen(THERE)) || strspn(next,"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-._~:/?#[]@!$&'()*+,;=%")!=strlen(next))
            return strstr(next,"accounts.google.com") || strstr(next,"ServiceLogin") ? NO_SIGN_IN : NO_SCRIPT;
        snprintf(ask,sizeof ask,"GET %s HTTP/1.1\r\nHost: " DRIVE_ANSWERS "\r\nUser-Agent: kahaf-os\r\nConnection: close\r\n\r\n",next+strlen(THERE)-1);
        l=dial(ctx,DRIVE_ANSWERS);
        rc=l.trouble;
        status=!rc && give(&l,ask,strlen(ask)) ? answer(&l,text,&body,next) : 0;
        hang_up(&l);
    }
    if (rc) return rc;
    if (!status || status==429 || status>=500) return NO_NET;
    if (status==401 || status==403) return NO_SIGN_IN;
    if (status!=200) return NO_SCRIPT;
    if (!strncmp(body,"KAHAF OK ",9) && !strncmp(body+9,hex,64)) return FINE;
    return !strncmp(body,"KAHAF KEY",9) ? WRONG_KEY : !strncmp(body,"KAHAF MANY",10) ? TOO_MANY : SCRIPT_ERROR;
}
