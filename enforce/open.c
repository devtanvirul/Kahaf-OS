#define _GNU_SOURCE
#include "open.h"
#include <arpa/inet.h>
#include <netinet/in.h>
#include <string.h>
#include <strings.h>
#include <sys/random.h>
#include <sys/socket.h>
#include <unistd.h>

#ifndef OPEN_PORT /* Another one only in tests. */
#define OPEN_PORT 53
#endif

/* Read from the public DNS on 2026-12-28. The apps may use more names, which the
 * owner can add. For WhatsApp only the servers for messages: pictures, voice
 * notes and calls use others (mmg.whatsapp.net). */
static const struct { unsigned char bit; const char *name; } known[]={
    {OPEN_BKASH,"www.bkash.com"},{OPEN_BKASH,"bkash.com"},{OPEN_BKASH,"api.bkash.com"},{OPEN_BKASH,"payment.bkash.com"},
    {OPEN_BKASH,"tokenized.pay.bka.sh"},{OPEN_BKASH,"scripts.pay.bka.sh"},
    {OPEN_NAGAD,"nagad.com.bd"},{OPEN_NAGAD,"www.nagad.com.bd"},{OPEN_NAGAD,"api.mynagad.com"},{OPEN_NAGAD,"app.mynagad.com"},
    {OPEN_NAGAD,"channel.mynagad.com"},
    {OPEN_WHATSAPP,"g.whatsapp.net"},{OPEN_WHATSAPP,"g-fallback.whatsapp.net"},{OPEN_WHATSAPP,"e1.whatsapp.net"},{OPEN_WHATSAPP,"e2.whatsapp.net"}};
_Static_assert(sizeof known/sizeof *known+PAYQR_NAMES<=OPEN_NAMES,"every name has a place");

static void close_socket(Opening *o)
{
    if (o->fd>=0) close(o->fd);
    o->fd=-1;
}

void opening_read(Opening *o)
{
    struct stat now={0};
    if (lstat("payqr",&now)) now=(struct stat){0};
    if (o->read && now.st_ino==o->file.st_ino && now.st_dev==o->file.st_dev && now.st_size==o->file.st_size &&
        now.st_mtim.tv_sec==o->file.st_mtim.tv_sec && now.st_mtim.tv_nsec==o->file.st_mtim.tv_nsec) return;
    PayQr q;
    bool on=payqr_read(&q) && q.open&OPEN_ON;
    close_socket(o);
    *o=(Opening){.fd=-1,.file=now,.read=true};
    if (!on) return;
    for (size_t i=0;i<sizeof known/sizeof *known;i++) if (q.open&known[i].bit) strcpy(o->name[o->names++],known[i].name);
    for (char *s=q.hosts;*s && o->names<OPEN_NAMES;) {
        size_t n=strcspn(s,"\n");
        memcpy(o->name[o->names],s,n);
        o->name[o->names++][n]=0;
        s+=n;
        if (*s) s++;
    }
    if (o->names) o->pace=q.pace;
}

size_t opening_question(const char *name,uint16_t id,unsigned char out[512])
{
    size_t n=12;
    memset(out,0,512);
    out[0]=(unsigned char)(id>>8);
    out[1]=(unsigned char)id;
    out[2]=1; /* recursion */
    out[5]=1;
    if (strlen(name)>253) return 0;
    while (*name) {
        size_t part=strcspn(name,".");
        if (!part || part>63) return 0;
        out[n++]=(unsigned char)part;
        memcpy(out+n,name,part);
        n+=part;
        name+=part;
        if (*name) name++;
    }
    n++;
    out[n+1]=1; /* A */
    out[n+3]=1; /* IN */
    return n+4;
}

/* The end of a name, or 0. What it says does not matter: our server follows the
 * other names of a host by itself, and the answer is to our question. */
static size_t past(const unsigned char *data,size_t size,size_t at)
{
    while (at<size) {
        unsigned n=data[at];
        if (!n) return at+1;
        if (n>=192) return at+2<=size ? at+2 : 0;
        if (n>63) return 0;
        at+=n+1;
    }
    return 0;
}

static void learn(Opening *o,const unsigned char *a,int64_t now)
{
    OpenRequest one={.op=GATE_ENDED,.count=1};
    memcpy(one.to[0],a,4);
    if (!gate_open_valid(&one,offsetof(OpenRequest,to)+4)) return;
    for (size_t i=0;i<o->count;i++) if (!memcmp(o->to[i],a,4)) { o->seen[i]=now; return; }
    if (o->count==OPEN_MAX) return;
    memcpy(o->to[o->count],a,4);
    o->seen[o->count++]=now;
    o->told=false;
}

void opening_answer(Opening *o,const unsigned char *data,size_t size,int64_t now)
{
    unsigned char question[512];
    if (size<12 || !(data[2]&128) || data[3]&15) return;
    unsigned id=(unsigned)data[0]<<8|data[1],count=(unsigned)data[6]<<8|data[7];
    size_t which=0;
    while (which<o->names && (!o->id[which] || o->id[which]!=id)) which++;
    if (which==o->names) return;
    size_t at=opening_question(o->name[which],o->id[which],question);
    if (!at || size<at || data[4] || data[5]!=1) return;
    for (size_t i=12;i<at;i++) if ((data[i]>='A' && data[i]<='Z' ? data[i]+32 : data[i])!=question[i]) return;
    o->id[which]=0;
    while (count-- && (at=past(data,size,at)) && at+10<=size) {
        size_t length=(size_t)data[at+8]<<8|data[at+9];
        if (at+10+length>size) return;
        if (!data[at] && data[at+1]==1 && !data[at+2] && data[at+3]==1 && length==4) learn(o,data+at+10,now);
        at+=10+length;
    }
}

static void ask(Opening *o)
{
    struct sockaddr_in to={.sin_family=AF_INET,.sin_port=htons(OPEN_PORT),.sin_addr.s_addr=htonl(INADDR_LOOPBACK)};
    close_socket(o); /* A new port each time. Late answers of the round before go with it. */
    o->fd=socket(AF_INET,SOCK_DGRAM|SOCK_CLOEXEC|SOCK_NONBLOCK,0);
    if (o->fd<0 || connect(o->fd,(struct sockaddr *)&to,sizeof to) || getrandom(o->id,sizeof o->id,0)!=(ssize_t)sizeof o->id) {
        close_socket(o);
        return;
    }
    for (size_t i=0;i<o->names;i++) {
        unsigned char data[512];
        if (!o->id[i]) o->id[i]=1;
        size_t size=opening_question(o->name[i],o->id[i],data);
        if (size) (void)!send(o->fd,data,size,MSG_NOSIGNAL);
    }
}

bool opening_step(Opening *o,int64_t now,bool wanted)
{
    unsigned char data[1500];
    ssize_t n;
    for (int i=0;o->fd>=0 && i<2*OPEN_NAMES;i++) {
        n=recv(o->fd,data,sizeof data,0);
        if (n>0) opening_answer(o,data,(size_t)n,now);
        else if (n<0) break;
    }
    for (size_t i=0;i<o->count;)
        if (now-o->seen[i]<=OPEN_KEEP) i++;
        else {
            o->count--;
            memmove(o->to+i,o->to+i+1,(o->count-i)*sizeof *o->to);
            memmove(o->seen+i,o->seen+i+1,(o->count-i)*sizeof *o->seen);
            o->told=false;
        }
    if (!o->pace || !wanted) close_socket(o);
    else if (now>=o->next || now+OPEN_ASK<o->next) {
        /* Soon again as long as there is no answer at all. */
        o->next=now+(o->count ? OPEN_ASK : 4);
        ask(o);
    }
    return !o->told;
}
