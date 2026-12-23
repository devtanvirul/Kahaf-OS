#define _GNU_SOURCE
#include "switches.h"
#include <openssl/crypto.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/un.h>
#include <unistd.h>

/* One request to the helper, which must be root. */
static bool helper(const unsigned char *ask,size_t length,unsigned char *out,size_t size,int seconds)
{
    struct sockaddr_un addr={.sun_family=AF_UNIX,.sun_path=CONTROL_SOCKET};
    struct timeval limit={.tv_sec=seconds};
    struct ucred peer;
    socklen_t peerSize=sizeof peer;
    int fd=socket(AF_UNIX,SOCK_SEQPACKET|SOCK_CLOEXEC,0);
    bool ok=fd>=0 && !setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&limit,sizeof limit) &&
        !connect(fd,(struct sockaddr *)&addr,sizeof addr) &&
        !getsockopt(fd,SOL_SOCKET,SO_PEERCRED,&peer,&peerSize) && !peer.uid &&
        send(fd,ask,length,MSG_NOSIGNAL)==(ssize_t)length &&
        recv(fd,out,size,MSG_TRUNC)==(ssize_t)size && !out[0];
    if (fd>=0) close(fd);
    return ok;
}

size_t switches_request(Admin *admin,const unsigned char *in,size_t n,unsigned char *out,int64_t now)
{
    const unsigned char *body=in+66;
    bool set=in[1]==SWITCH_SET,wifi=in[1]==SWITCH_WIFI,dhcp=in[1]==SWITCH_DHCP,plan=in[1]==SWITCH_PLAN,
        keep=in[1]==SWITCH_KEEP,uplink=in[1]==SWITCH_UPLINK,radio=in[1]==SWITCH_RADIO,line=in[1]==SWITCH_LINE;
    out[0]=4;
    if (n!=(wifi ? 66U+WIFI_REQUEST : dhcp ? 66U+DHCP_REQUEST :
            plan ? 66U+SCHEDULE_REQUEST : keep ? 66U+KEEP_REQUEST : uplink ? 66U+UPLINK_REQUEST :
            radio ? 66U+RADIO_REQUEST : line ? 66U+LINE_REQUEST : set ? 69U : 67U) ||
        (wifi ? body[0]<WIFI_READ || body[0]>WIFI_UNDO : dhcp ? body[0]<DHCP_READ || body[0]>DHCP_UNDO :
         plan ? body[0]<SCHEDULE_READ || body[0]>SCHEDULE_NOW :
         keep ? body[0]!=KEEP_READ && body[0]!=KEEP_SET && body[0]!=MODE_READ && body[0]!=MODE_SET :
         uplink ? body[0]<UPLINK_READ || body[0]>UPLINK_UNDO :
         radio ? body[0]!=RADIO_READ && body[0]!=RADIO_SET :
         line ? body[0]!=LINE_READ && body[0]!=LINE_SET :
        set ? body[0]>=CONTROL_OPTIONS || body[1]>1 || body[2]>1 : body[0]!=1)) return 1;
    Ticket t;
    memcpy(&t,in+2,sizeof t);
    bool allowed=admin_authorized(admin,&t,now);
    OPENSSL_cleanse(&t,sizeof t);
    if (!allowed) { out[0]=2; return 1; }
    const unsigned char change[]={CONTROL_SET,body[0],set ? body[1] : 0,set ? body[2] : 0},read=CONTROL_READ;
    size_t size=wifi ? WIFI_REPLY : dhcp ? DHCP_REPLY : plan ? SCHEDULE_REPLY : keep ? KEEP_REPLY :
        uplink ? UPLINK_REPLY : radio ? RADIO_REPLY : line ? LINE_REPLY : CONTROL_REPLY;
    bool ok=wifi ? helper(body,WIFI_REQUEST,out,size,body[0]==WIFI_READ ? 10 : 45) :
        dhcp ? helper(body,DHCP_REQUEST,out,size,body[0]==DHCP_READ ? 10 : 45) :
        plan ? helper(body,SCHEDULE_REQUEST,out,size,30) :
        keep ? helper(body,KEEP_REQUEST,out,size,45) :
        uplink ? helper(body,UPLINK_REQUEST,out,size,body[0]==UPLINK_READ ? 10 : 45) :
        line ? helper(body,LINE_REQUEST,out,size,45) :
        radio ? helper(body,RADIO_REQUEST,out,size,body[0]==RADIO_READ ? 10 : 45) :
        set ? helper(change,sizeof change,out,size,30) : helper(&read,1,out,size,5);
    if (!ok) {
        memset(out,0,size);
        out[1]=wifi || dhcp || uplink || radio ? WIFI_ABSENT : CONTROL_ABSENT;
    }
    return size;
}
