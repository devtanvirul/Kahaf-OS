#define _GNU_SOURCE
#include "switches.h"
#include <openssl/crypto.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/un.h>
#include <unistd.h>

size_t switches_request(Admin *admin,const unsigned char *in,size_t n,unsigned char *out,int64_t now)
{
    bool set=in[1]==SWITCH_SET;
    out[0]=4;
    if (n!=(set ? 69U : 67U) || (set ? in[66]>=CONTROL_OPTIONS || in[67]>1 || in[68]>1 : in[66]!=1)) return 1;
    Ticket t;
    memcpy(&t,in+2,sizeof t);
    bool allowed=admin_authorized(admin,&t,now);
    OPENSSL_cleanse(&t,sizeof t);
    if (!allowed) { out[0]=2; return 1; }
    const unsigned char ask[]={set ? CONTROL_SET : CONTROL_READ,in[66],set ? in[67] : 0,set ? in[68] : 0};
    struct sockaddr_un addr={.sun_family=AF_UNIX,.sun_path=CONTROL_SOCKET};
    struct timeval limit={.tv_sec=set ? 30 : 5};
    struct ucred peer;
    socklen_t size=sizeof peer;
    size_t length=set ? sizeof ask : 1;
    int fd=socket(AF_UNIX,SOCK_SEQPACKET|SOCK_CLOEXEC,0);
    bool ok=fd>=0 && !setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&limit,sizeof limit) &&
        !connect(fd,(struct sockaddr *)&addr,sizeof addr) &&
        !getsockopt(fd,SOL_SOCKET,SO_PEERCRED,&peer,&size) && !peer.uid &&
        send(fd,ask,length,MSG_NOSIGNAL)==(ssize_t)length &&
        recv(fd,out,CONTROL_REPLY,MSG_TRUNC)==CONTROL_REPLY && !out[0];
    if (fd>=0) close(fd);
    if (!ok) {
        memset(out,0,CONTROL_REPLY);
        out[1]=CONTROL_ABSENT;
    }
    return CONTROL_REPLY;
}
