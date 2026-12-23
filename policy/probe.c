#define _GNU_SOURCE
#include "probe.h"
#include <arpa/inet.h>
#include <errno.h>
#include <openssl/crypto.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <sys/random.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#ifndef PROBE_ROUTES
#define PROBE_ROUTES "/proc/net/route"
#endif
#ifndef PROBE_PORT
#define PROBE_PORT 53
#endif
enum { WAIT_MS=1500, LABEL=16 };

static bool routed(void)
{
    char line[256];
    bool found=false;
    FILE *f=fopen(PROBE_ROUTES,"re");
    while (f && !found && fgets(line,sizeof line,f)) {
        unsigned to,by,flags,mask;
        found=sscanf(line,"%*s %x %x %x %*s %*s %*s %x",&to,&by,&flags,&mask)==4 && !to && !mask && (flags&1);
    }
    if (f) fclose(f);
    return found;
}

static int64_t clock_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC,&t);
    return (int64_t)t.tv_sec*1000+t.tv_nsec/1000000;
}

static enum ProbeDns ask(unsigned *took)
{
    static const unsigned char tail[]="\7example\3com\0\0\1\0\1"; /* and the closing zero, not sent */
    unsigned char question[12+1+LABEL+sizeof tail-1]={0},reply[512],random[2+LABEL];
    struct sockaddr_in to={.sin_family=AF_INET,.sin_port=htons(PROBE_PORT),.sin_addr.s_addr=htonl(INADDR_LOOPBACK)};
    if (getrandom(random,sizeof random,0)!=sizeof random) return PROBE_SILENT;
    memcpy(question,random,2);
    question[2]=question[5]=1; /* recursion wanted, one question */
    question[12]=LABEL;
    for (int i=0;i<LABEL;i++) question[13+i]=(unsigned char)('a'+random[2+i]%26);
    memcpy(question+13+LABEL,tail,sizeof tail-1);
    int fd=socket(AF_INET,SOCK_DGRAM|SOCK_CLOEXEC|SOCK_NONBLOCK,0);
    enum ProbeDns result=PROBE_SILENT;
    int64_t begin=clock_ms();
    if (fd<0 || connect(fd,(struct sockaddr *)&to,sizeof to) ||
        send(fd,question,sizeof question,MSG_NOSIGNAL)!=(ssize_t)sizeof question) {
        if (fd>=0) close(fd);
        return PROBE_SILENT;
    }
    for (int64_t left=WAIT_MS;left>0 && result==PROBE_SILENT;left=WAIT_MS-(clock_ms()-begin)) {
        struct pollfd p={.fd=fd,.events=POLLIN};
        if (poll(&p,1,(int)left)<=0) continue;
        ssize_t n=recv(fd,reply,sizeof reply,0);
        /* The kernel reports a closed port here. */
        if (n<0 && errno==ECONNREFUSED) result=PROBE_ABSENT;
        if (n<(ssize_t)sizeof question || memcmp(reply,question,2) || !(reply[2]&0x80) ||
            memcmp(reply+12,question+12,sizeof question-12)) continue;
        /* "No such name" comes from outside too. */
        result=(reply[3]&15)==0 || (reply[3]&15)==3 ? PROBE_ANSWER : PROBE_REFUSED;
    }
    close(fd);
    *took=(unsigned)(clock_ms()-begin);
    return result;
}

size_t probe_request(Admin *admin,const unsigned char *in,size_t n,unsigned char *out,int64_t now)
{
    out[0]=4;
    if (n!=67 || in[66]!=1) return 1;
    Ticket t;
    memcpy(&t,in+2,sizeof t);
    bool allowed=admin_authorized(admin,&t,now);
    OPENSSL_cleanse(&t,sizeof t);
    if (!allowed) { out[0]=2; return 1; }
    unsigned took=0;
    out[0]=0;
    out[1]=routed();
    out[2]=(unsigned char)ask(&took);
    if (took>65535) took=65535;
    out[3]=(unsigned char)(took>>8);
    out[4]=(unsigned char)took;
    return PROBE_REPLY;
}
