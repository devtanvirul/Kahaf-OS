/* Isolated procd lab. Private, same-build records for one fixed test pair.
 * The producer is a disposable fixture, never a live identity source. */
#define _GNU_SOURCE
#include "../../policy/leases.h"
#include "../../policy/ownership6.h"
#include <assert.h>
#include <net/if.h>
#include <stdlib.h>
#include <string.h>
#include <sys/random.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

static const struct sockaddr_un addr={.sun_family=AF_UNIX,.sun_path="/tmp/mode-feed.sock"};
typedef struct { unsigned char nonce[16]; } Challenge;
typedef struct {
    Challenge challenge;
    char lease[96];
    Binding6 records[2];
} Snapshot;
static const uint8_t station[6]={2,0xab,0,0,0,1};
static const uint8_t address[16]={0x20,1,0xd,0xb8,0,1,[15]=2};

static unsigned long seconds(void)
{
    struct timespec t;
    assert(!clock_gettime(CLOCK_MONOTONIC,&t));
    return t.tv_sec+1;
}

static struct ucred identity(int fd)
{
    struct ucred c;
    socklen_t len=sizeof c;
    assert(!getsockopt(fd,SOL_SOCKET,SO_PEERCRED,&c,&len) && len==sizeof c);
    return c;
}

#ifdef MODE_FEED_PRODUCER
int main(void)
{
    assert(getuid()==0);
    alarm(85);
    int listener=socket(AF_UNIX,SOCK_SEQPACKET,0);
    assert(listener>=0 && !bind(listener,(const void *)&addr,sizeof addr));
    assert(!chown(addr.sun_path,0,1501) && !chmod(addr.sun_path,0660) && !listen(listener,1));
    Challenge prior={0};
    pid_t previous=0;
    /* Boot, OpenWrt, failed change rollback, respawn, Kahaf. */
    for (int phase=0;phase<5;phase++) {
        int fd=accept(listener,NULL,NULL);
        assert(fd>=0);
        struct ucred peer=identity(fd);
        assert(peer.uid==1501 && peer.gid==1501);
        if (phase==3) assert(previous!=peer.pid);
        else if (phase) assert(previous==peer.pid);
        previous=peer.pid;
        Challenge current;
        assert(recv(fd,&current,sizeof current,MSG_TRUNC)==sizeof current);
        assert(memcmp(&prior,&current,sizeof prior));
        for (int test=0;test<4;test++) {
            Snapshot s={.challenge=test==0 ? prior : current};
            unsigned long now=seconds();
            snprintf(s.lease,sizeof s.lease,"%lu 02:ab:00:00:00:01 10.23.2.2 * *\n",
                     test==1 ? now : now+120);
            Binding6 *b=s.records;
            memcpy(b->address,address,sizeof address);
            memcpy(b->station,station,sizeof station);
            b->confirmed=true;
            b->interface=if_nametoindex("eth1");
            b->origin=DHCP6_RESOLVED;
            b->expires=now+120;
            if (test==2) {
                s.records[1]=*b;
                s.records[1].station[5]=2;
            }
            assert(!access("/tmp/mode-state/held",F_OK));
            assert(send(fd,&s,sizeof s,MSG_NOSIGNAL)==sizeof s);
            unsigned char ok=0;
            assert(recv(fd,&ok,1,MSG_TRUNC)==1 && ok==(test==3));
        }
        prior=current;
        close(fd);
    }
    assert(!unlink(addr.sun_path));
    puts("PASS supervised binding challenges, replay, expired lease and IPv6 conflict held");
}
#else
static bool matches(Snapshot *s,const Challenge *request)
{
    if (memcmp(&s->challenge,request,sizeof *request)) return false;
    size_t size=strnlen(s->lease,sizeof s->lease);
    if (!size || size==sizeof s->lease) return false;
    FILE *f=fmemopen(s->lease,size,"r");
    if (!f) return false;
    LeaseTable table={0};
    unsigned long now=seconds();
    enum LeaseResult result=lease_update(&table,f,0x0a170201,1,now);
    fclose(f);
    const Lease *l=lease_lookup(&table,station,now);
    return result==LEASE_OK && l && l->address==0x0a170202 &&
        owned6(s->records,2,address,if_nametoindex("eth1"),address,station,now);
}

bool mode_evidence(void)
{
    int fd=socket(AF_UNIX,SOCK_SEQPACKET|SOCK_CLOEXEC,0);
    if (fd<0) return false;
    struct timeval timeout={.tv_sec=4};
    Challenge request;
    bool ready=!setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&timeout,sizeof timeout) &&
        !connect(fd,(const void *)&addr,sizeof addr) && identity(fd).uid==0 &&
        getrandom(&request,sizeof request,0)==sizeof request &&
        send(fd,&request,sizeof request,MSG_NOSIGNAL)==sizeof request;
    for (int i=0;ready && i<4;i++) {
        Snapshot s;
        if (recv(fd,&s,sizeof s,MSG_TRUNC)!=sizeof s) break;
        unsigned char ok=matches(&s,&request);
        if (send(fd,&ok,1,MSG_NOSIGNAL)!=1) break;
        if (ok) {
            close(fd);
            return true;
        }
    }
    close(fd);
    return false;
}
#endif
