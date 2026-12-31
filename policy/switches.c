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

/* Requests that pass through unchanged: their actions, sizes, and the seconds
 * that a read and a change can take. */
static const struct { unsigned char op,first,last,request,reply,read,change; } passes[]={
    {SWITCH_WIFI,WIFI_READ,WIFI_UNDO,WIFI_REQUEST,WIFI_REPLY,10,45},
    {SWITCH_WIFI,HOME_READ,HOME_ADD,WIFI_REQUEST,WIFI_REPLY,10,45},
    {SWITCH_DHCP,DHCP_READ,DHCP_UNDO,DHCP_REQUEST,DHCP_REPLY,10,45},
    {SWITCH_PLAN,SCHEDULE_READ,SCHEDULE_NOW,SCHEDULE_REQUEST,SCHEDULE_REPLY,30,30},
    {SWITCH_KEEP,KEEP_READ,KEEP_SET,KEEP_REQUEST,KEEP_REPLY,10,45},
    {SWITCH_KEEP,MODE_READ,MODE_SET,KEEP_REQUEST,KEEP_REPLY,10,45},
    {SWITCH_UPLINK,UPLINK_READ,UPLINK_UNDO,UPLINK_REQUEST,UPLINK_REPLY,10,45},
    {SWITCH_RADIO,RADIO_READ,RADIO_SET,RADIO_REQUEST,RADIO_REPLY,10,45},
    {SWITCH_LINE,LINE_READ,LINE_SET,LINE_REQUEST,LINE_REPLY,10,45},
    {SWITCH_GUEST,GUEST_READ,GUEST_UNDO,GUEST_REQUEST,GUEST_REPLY,10,60},
    {SWITCH_REACH,REACH_READ,REACH_SET,KEEP_REQUEST,REACH_REPLY,10,45}};
_Static_assert((int)WIFI_ABSENT==(int)CONTROL_ABSENT,"both kinds of reply share this result");

bool switches_firmware(const unsigned char in[FIRMWARE_REQUEST],unsigned char out[FIRMWARE_REPLY])
{
    return helper(in,FIRMWARE_REQUEST,out,FIRMWARE_REPLY,in[0]==FIRMWARE_READ ? 10 : 150);
}

bool switches_known(unsigned char op)
{
    bool found=op==SWITCH_READ || op==SWITCH_SET;
    for (size_t i=0;i<sizeof passes/sizeof *passes;i++) found|=op==passes[i].op;
    return found;
}

size_t switches_request(Admin *admin,const unsigned char *in,size_t n,unsigned char *out,int64_t now)
{
    const unsigned char *body=in+66;
    bool set=in[1]==SWITCH_SET;
    size_t pass=0,size=CONTROL_REPLY;
    out[0]=4;
    if (n<67) return 1;
    if (set || in[1]==SWITCH_READ) {
        pass=sizeof passes/sizeof *passes;
        if (n!=(set ? 69U : 67U) || (set ? body[0]>=CONTROL_OPTIONS || body[1]>1 || body[2]>1 : body[0]!=1)) return 1;
    } else {
        while (pass<sizeof passes/sizeof *passes && (in[1]!=passes[pass].op || body[0]<passes[pass].first ||
            body[0]>passes[pass].last || n!=66U+passes[pass].request)) pass++;
        if (pass==sizeof passes/sizeof *passes) return 1;
        size=passes[pass].reply;
    }
    Ticket t;
    memcpy(&t,in+2,sizeof t);
    bool allowed=admin_authorized(admin,&t,now);
    OPENSSL_cleanse(&t,sizeof t);
    if (!allowed) { out[0]=2; return 1; }
    const unsigned char change[]={CONTROL_SET,body[0],set ? body[1] : 0,set ? body[2] : 0},read=CONTROL_READ;
    bool ok=set ? helper(change,sizeof change,out,size,30) : in[1]==SWITCH_READ ? helper(&read,1,out,size,5) :
        helper(body,passes[pass].request,out,size,body[0]==passes[pass].first ? passes[pass].read : passes[pass].change);
    if (!ok) {
        memset(out,0,size);
        out[1]=CONTROL_ABSENT;
    }
    return size;
}
