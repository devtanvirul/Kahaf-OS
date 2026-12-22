#define _GNU_SOURCE
#include <pwd.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/timex.h>
#include <sys/un.h>
#include <unistd.h>

/* Synthetic guest only. Verify the responding peer is the PID reported by
 * ubus, then check authentication on the service wire protocol. */
int main(int argc,char **argv)
{
    if (argc!=2) return 1;
    if (!strcmp(argv[1],"clock-sync")) {
        /* Same status BusyBox ntpd sets after its first small correction. */
        struct timex t={.modes=ADJ_OFFSET|ADJ_STATUS|ADJ_TIMECONST,.status=STA_PLL,.constant=2};
        return adjtimex(&t)<0;
    }
    struct passwd *pw=getpwnam("kahaf");
    if (!pw || !pw->pw_uid || !pw->pw_gid || setgid(pw->pw_gid) || setuid(pw->pw_uid))
        return 2;
    if (!strcmp(argv[1],"tls-init") || !strcmp(argv[1],"tls-rotate")) {
        execl("/usr/libexec/kahaf/admin","admin",argv[1],"/etc/kahaf","10.23.1.1",(char *)NULL);
        return 6;
    }
    if (!strcmp(argv[1],"setup") || !strcmp(argv[1],"recover")) {
        execl("/usr/libexec/kahaf/httpsd","httpsd","eth0","eth1","10.23.1.1",argv[1],(char *)NULL);
        return 6;
    }
    if (!strcmp(argv[1],"bootstrap")) {
        execl("/usr/libexec/kahaf/admin","admin","bootstrap","/etc/kahaf",(char *)NULL);
        return 6;
    }
    if (!strcmp(argv[1],"panel")) {
        execl("/usr/libexec/kahaf/panel.cgi","panel.cgi",(char *)NULL);
        return 6;
    }
    int fd=socket(AF_UNIX,SOCK_SEQPACKET,0);
    struct sockaddr_un addr={.sun_family=AF_UNIX,.sun_path="/var/run/kahaf-admin/control.sock"};
    if (fd<0 || connect(fd,(struct sockaddr *)&addr,sizeof addr)) return 3;
    struct ucred peer;
    socklen_t sz=sizeof peer;
    if (getsockopt(fd,SOL_SOCKET,SO_PEERCRED,&peer,&sz) || sz!=sizeof peer ||
        peer.pid!=atoi(argv[1]) || peer.uid!=getuid() || peer.gid!=getgid()) return 4;
    uint8_t request[74]={1,3}, response[256];
    alarm(4);
    if (send(fd,request,sizeof request,0)!=sizeof request ||
        recv(fd,response,sizeof response,0)!=1 || response[0]!=2) return 5;
    printf("Verified authenticated-read gate at PID %d uid %d gid %d\n",peer.pid,peer.uid,peer.gid);
    return 0;
}
