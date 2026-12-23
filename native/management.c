#define _GNU_SOURCE
#include "management.h"
#include <arpa/inet.h>
#include <errno.h>
#include <net/if.h>
#include <ifaddrs.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

static int reject(int fd)
{
    int err=errno;
    close(fd);
    errno=err;
    return -1;
}

static int assigned(const char *name, const struct sockaddr *addr)
{
    struct ifaddrs *all=NULL;
    if (getifaddrs(&all)) return 0;
    int found=0;
    for (struct ifaddrs *it=all;it;it=it->ifa_next) {
        if (!it->ifa_addr || it->ifa_addr->sa_family!=addr->sa_family ||
            !(it->ifa_flags&IFF_UP) || strcmp(it->ifa_name,name)) continue;
        if (addr->sa_family==AF_INET) {
            const struct sockaddr_in *a=(const struct sockaddr_in *)addr;
            const struct sockaddr_in *b=(const struct sockaddr_in *)it->ifa_addr;
            found=a->sin_addr.s_addr==b->sin_addr.s_addr;
        } else {
            const struct sockaddr_in6 *a=(const struct sockaddr_in6 *)addr;
            const struct sockaddr_in6 *b=(const struct sockaddr_in6 *)it->ifa_addr;
            found=IN6_ARE_ADDR_EQUAL(&a->sin6_addr,&b->sin6_addr);
        }
        if (found) break;
    }
    freeifaddrs(all);
    return found;
}

int management_address(const char *mgmt, const char *address)
{
    struct sockaddr_in v4={.sin_family=AF_INET};
    struct sockaddr_in6 v6={.sin6_family=AF_INET6};
    if (inet_pton(AF_INET,address,&v4.sin_addr)==1) return assigned(mgmt,(const struct sockaddr *)&v4);
    return inet_pton(AF_INET6,address,&v6.sin6_addr)==1 && assigned(mgmt,(const struct sockaddr *)&v6);
}

int management_socket(const char *mgmt, const char *customer,
                      const char *address, int port)
{
    errno=EINVAL;
    if (!mgmt || !*mgmt || !address || port<0 || port>65535 ||
        strlen(mgmt)>=IFNAMSIZ) return -1;
    int local=!strcmp(mgmt,"lo");
    if (local) {
        if (customer || (strcmp(address,"127.0.0.1") && strcmp(address,"::1"))) return -1;
    } else {
        if (!customer || !*customer || strlen(customer)>=IFNAMSIZ ||
            !strcmp(customer,"lo") || !strcmp(mgmt,customer)) return -1;
        unsigned m=if_nametoindex(mgmt), c=if_nametoindex(customer);
        /* A missing device may still come. EINVAL stays wrong for good. */
        errno=!m || !c ? ENODEV : EINVAL;
        if (!m || !c || m==c) return -1;
    }

    struct sockaddr_in v4={.sin_family=AF_INET,.sin_port=htons(port)};
    struct sockaddr_in6 v6={.sin6_family=AF_INET6,.sin6_port=htons(port)};
    const struct sockaddr *addr;
    socklen_t size;
    if (inet_pton(AF_INET,address,&v4.sin_addr)==1) {
        uint32_t ip=ntohl(v4.sin_addr.s_addr);
        if (!local && ip>>24!=10 && ip>>20!=0xac1 && ip>>16!=0xc0a8) return -1;
        addr=(const struct sockaddr *)&v4;
        size=sizeof v4;
    } else if (inet_pton(AF_INET6,address,&v6.sin6_addr)==1) {
        if (!local && (v6.sin6_addr.s6_addr[0]&0xfe)!=0xfc) return -1;
        addr=(const struct sockaddr *)&v6;
        size=sizeof v6;
    } else return -1;

    if (!local && !assigned(mgmt,addr)) {
        errno=EADDRNOTAVAIL;
        return -1;
    }
    int fd=socket(addr->sa_family,SOCK_STREAM|SOCK_CLOEXEC,IPPROTO_TCP);
    if (fd<0) return -1;
    int on=1;
    /* Allow supervised restarts while closed TLS sessions are in TIME_WAIT.
     * Never enable SO_REUSEPORT or share a live listener. */
    if (!local && setsockopt(fd,SOL_SOCKET,SO_REUSEADDR,&on,sizeof on)) return reject(fd);
    if (addr->sa_family==AF_INET6 &&
        setsockopt(fd,IPPROTO_IPV6,IPV6_V6ONLY,&on,sizeof on)) return reject(fd);
    if (setsockopt(fd,SOL_SOCKET,SO_BINDTODEVICE,mgmt,strlen(mgmt)+1) ||
        bind(fd,addr,size)) return reject(fd);
    char actual[IFNAMSIZ]={0};
    socklen_t n=sizeof actual;
    if (getsockopt(fd,SOL_SOCKET,SO_BINDTODEVICE,actual,&n) ||
        n!=strlen(mgmt)+1 || memcmp(mgmt,actual,n)) return reject(fd);
    return fd;
}
