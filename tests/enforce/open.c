#define _GNU_SOURCE
/* The names that stay open: settings, questions, answers and how long an address
 * is kept. The answers are made here, nothing leaves this computer. */
#include "../../enforce/open.h"
#include <arpa/inet.h>
#include <assert.h>
#include <netinet/in.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

/* An answer to this question: another name of the host, then these addresses. */
static size_t reply(const unsigned char *question,size_t size,const unsigned char (*to)[4],int count,unsigned char *out)
{
    static const unsigned char alias[]={0xc0,12,0,5,0,1,0,0,0,9,0,4,1,'x',0xc0,12};
    memcpy(out,question,size);
    out[2]|=128;
    out[7]=(unsigned char)(count+1);
    memcpy(out+size,alias,sizeof alias);
    size+=sizeof alias;
    for (int i=0;i<count;i++) {
        memcpy(out+size,(unsigned char[]){0xc0,(unsigned char)(size-4),0,1,0,1,0,0,0,9,0,4},12);
        memcpy(out+size+12,to[i],4);
        size+=16;
    }
    return size;
}

int main(int argc,char **argv)
{
    assert(argc==2 && !chdir(argv[1]));
    static const unsigned char good[][4]={{104,18,13,30},{104,18,12,30}},bad[][4]={{10,66,0,1},{192,168,1,1},{127,0,0,1}};
    unsigned char ask[512],data[1500];
    static Opening o={.fd=-1};
    opening_read(&o);
    assert(!o.pace && !o.names && opening_step(&o,100,true)); /* told once that nothing is open */
    o.told=true;
    assert(!opening_step(&o,200,true) && o.fd<0);
    PayQr q={.open=OPEN_ON|OPEN_WHATSAPP,.pace=256,.hosts="app.bank.example\ncdn.bank.example"};
    assert(!payqr_save(&q));
    opening_read(&o);
    assert(o.pace==256 && o.names==6 && !strcmp(o.name[0],"g.whatsapp.net") && !strcmp(o.name[5],"cdn.bank.example"));
    for (size_t i=0;i<o.names;i++) assert(!strstr(o.name[i],"mmg") && !strstr(o.name[i],"web."));
    q.open=OPEN_WHATSAPP|OPEN_BKASH|OPEN_NAGAD;
    assert(!payqr_save(&q));
    opening_read(&o);
    assert(!o.pace); /* the main switch is off */
    q.open|=OPEN_ON;
    assert(!payqr_save(&q));
    opening_read(&o);
    assert(o.names==17 && o.pace==256);
    /* Questions go out only for somebody who needs them, and to this router only. */
    int server=socket(AF_INET,SOCK_DGRAM,0);
    struct sockaddr_in at={.sin_family=AF_INET,.sin_port=htons(OPEN_PORT),.sin_addr.s_addr=htonl(INADDR_LOOPBACK)},from;
    socklen_t length=sizeof from;
    assert(!bind(server,(struct sockaddr *)&at,sizeof at) && !setsockopt(server,SOL_SOCKET,SO_RCVTIMEO,&(struct timeval){.tv_usec=300000},sizeof(struct timeval)));
    o.told=true;
    assert(!opening_step(&o,1000,false) && o.fd<0 && recv(server,data,sizeof data,0)<0);
    assert(!opening_step(&o,1000,true) && o.fd>=0);
    ssize_t n=recvfrom(server,ask,sizeof ask,0,(struct sockaddr *)&from,&length);
    assert(n>20 && !memcmp(ask+12,"\3www\5bkash\3com\0\0\1\0\1",19));
    size_t size=reply(ask,(size_t)n,good,2,data);
    assert(sendto(server,data,size,0,(struct sockaddr *)&from,length)==(ssize_t)size);
    assert(opening_step(&o,1001,true) && o.count==2 && !memcmp(o.to[1],good[1],4));
    o.told=true;
    /* The same again changes nothing, nor does an answer nobody asked for. */
    assert(sendto(server,data,size,0,(struct sockaddr *)&from,length)==(ssize_t)size && !opening_step(&o,1002,true) && o.count==2);
    n=recv(server,ask,sizeof ask,0);
    assert(n>20);
    size=reply(ask,(size_t)n,bad,3,data);
    Opening before=o;
    opening_answer(&o,data,size,1003);
    assert(o.count==2 && o.told); /* an address of a private network is never opened */
    /* Broken answers: every length, every changed byte. */
    size=reply(ask,(size_t)n,(const unsigned char [][4]){{8,8,4,4}},1,data);
    for (size_t cut=0;cut<size;cut++) { o=before; opening_answer(&o,data,cut,1003); assert(o.count==2); }
    for (size_t i=0;i<size;i++) for (int v=0;v<256;v++) {
        unsigned char copy[1500];
        memcpy(copy,data,size);
        copy[i]=(unsigned char)v;
        o=before;
        opening_answer(&o,copy,size,1003);
        assert(o.count<=4); /* the other name can turn into an address too */
    }
    o=before;
    opening_answer(&o,data,size,1003);
    assert(o.count==3 && !o.told);
    /* An address that nobody names any more closes after an hour. */
    o.told=true;
    assert(!opening_step(&o,1001+OPEN_KEEP,true));
    while (recv(server,ask,sizeof ask,MSG_DONTWAIT)>0) {}
    assert(opening_step(&o,1003+OPEN_KEEP,true) && o.count==1);
    assert(opening_step(&o,1004+OPEN_KEEP,true) && !o.count);
    assert(!opening_question("a..b",1,ask) && !opening_question(".a",1,ask));
    /* A damaged file opens nothing. */
    assert(!truncate("payqr",100));
    opening_read(&o);
    assert(!o.pace && !o.count && !unlink("payqr"));
    close(server);
    puts("PASS names that stay open: switches, questions, only public addresses, broken answers, expiry");
    return 0;
}
