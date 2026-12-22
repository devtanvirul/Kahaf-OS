/* Isolated report guest only. No route is advertised. */
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <assert.h>
#include <linux/rtnetlink.h>
#include <net/if.h>
#include <netinet/icmp6.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#ifndef MODE_ADVERTISE
static const unsigned char enrolled[6]={2,0xab,0,0,0,1};

static void timeout(int fd)
{
    struct timeval t={.tv_sec=2};
    assert(!setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&t,sizeof t));
}

#endif
#ifdef MODE_ADVERTISE
int main(void)
{
    FILE *f=fopen("/proc/cmdline","r");
    char line[4096];
    assert(f && fgets(line,sizeof line,f) && strstr(line,"kahaf_reports=1"));
    fclose(f);
    int fd=socket(AF_INET6,SOCK_RAW,IPPROTO_ICMPV6), hops=255;
    unsigned index=if_nametoindex("eth1");
    assert(fd>=0 && index);
    assert(!setsockopt(fd,IPPROTO_IPV6,IPV6_MULTICAST_HOPS,&hops,sizeof hops));
    struct sockaddr_in6 dst={.sin6_family=AF_INET6,.sin6_scope_id=index};
    assert(inet_pton(AF_INET6,"ff02::1",&dst.sin6_addr)==1);
    struct { struct nd_router_advert ra; struct nd_opt_prefix_info p; } packet={0};
    packet.ra.nd_ra_type=ND_ROUTER_ADVERT;
    packet.ra.nd_ra_curhoplimit=64;
    packet.p.nd_opt_pi_type=ND_OPT_PREFIX_INFORMATION;
    packet.p.nd_opt_pi_len=4;
    packet.p.nd_opt_pi_prefix_len=64;
    packet.p.nd_opt_pi_flags_reserved=ND_OPT_PI_FLAG_ONLINK|ND_OPT_PI_FLAG_AUTO;
    packet.p.nd_opt_pi_valid_time=htonl(300);
    packet.p.nd_opt_pi_preferred_time=htonl(240);
    assert(inet_pton(AF_INET6,"2001:db8:1::",&packet.p.nd_opt_pi_prefix)==1);
    for (int i=0;i<3;i++) {
        assert(sendto(fd,&packet,sizeof packet,0,(void *)&dst,sizeof dst)==sizeof packet);
        usleep(300000);
    }
    close(fd);
}
#else
static void neighbor(unsigned index,const void *address)
{
    int fd=socket(AF_NETLINK,SOCK_RAW,NETLINK_ROUTE);
    assert(fd>=0);
    timeout(fd);
    struct {struct nlmsghdr h; struct ndmsg n;} req={0};
    req.h.nlmsg_len=sizeof req;
    req.h.nlmsg_type=RTM_GETNEIGH;
    req.h.nlmsg_flags=NLM_F_REQUEST|NLM_F_DUMP;
    req.h.nlmsg_seq=1;
    req.n.ndm_family=AF_INET6;
    struct sockaddr_nl kernel={.nl_family=AF_NETLINK};
    assert(sendto(fd,&req,sizeof req,0,(void *)&kernel,sizeof kernel)==sizeof req);
    for (;;) {
        _Alignas(struct nlmsghdr) char buf[8192];
        int len=recv(fd,buf,sizeof buf,0);
        assert(len>0);
        for (struct nlmsghdr *h=(void *)buf;NLMSG_OK(h,len);h=NLMSG_NEXT(h,len)) {
            assert(h->nlmsg_type==RTM_NEWNEIGH);
            struct ndmsg *n=NLMSG_DATA(h);
            if (n->ndm_ifindex!=(int)index || n->ndm_family!=AF_INET6 ||
                !(n->ndm_state&(NUD_REACHABLE|NUD_STALE|NUD_DELAY|NUD_PROBE))) continue;
            int left=NLMSG_PAYLOAD(h,sizeof *n);
            int ip=0,mac=0;
            for (struct rtattr *a=(void *)(n+1);RTA_OK(a,left);a=RTA_NEXT(a,left)) {
                if (a->rta_type==NDA_DST && RTA_PAYLOAD(a)==16) ip=!memcmp(RTA_DATA(a),address,16);
                if (a->rta_type==NDA_LLADDR && RTA_PAYLOAD(a)==6) mac=!memcmp(RTA_DATA(a),enrolled,6);
            }
            if (ip && mac) { close(fd); return; }
        }
    }
}

void confirm_link(const unsigned char address[16],const void *challenge)
{
    int fd=socket(AF_INET6,SOCK_DGRAM,0);
    unsigned index=if_nametoindex("eth1");
    assert(fd>=0 && index && !setsockopt(fd,SOL_SOCKET,SO_BINDTODEVICE,"eth1",5));
    timeout(fd);
    struct sockaddr_in6 src={.sin6_family=AF_INET6};
    assert(inet_pton(AF_INET6,"2001:db8:1::1",&src.sin6_addr)==1);
    assert(!bind(fd,(void *)&src,sizeof src));
    struct sockaddr_in6 dst={.sin6_family=AF_INET6,.sin6_port=htons(49172)};
    memcpy(&dst.sin6_addr,address,16);
    assert(!connect(fd,(void *)&dst,sizeof dst));
    unsigned char reply[17];
    assert(send(fd,challenge,16,0)==16 && recv(fd,reply,sizeof reply,0)==16);
    assert(!memcmp(reply,challenge,16));
    close(fd);
    neighbor(index,address);
}
#endif
