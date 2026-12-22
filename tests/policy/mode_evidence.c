/* Isolated guest only. A pinned station must hold the DHCP lease and
 * answer a fresh challenge from its independently observed SLAAC address. */
#define _GNU_SOURCE
#include "../../policy/leases.h"
#include "../../policy/source.h"
#include "../../policy/ownership6.h"
#include <assert.h>
#include <net/if.h>
#include <grp.h>
#include <sys/wait.h>
#include <fcntl.h>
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
    char lease[1025];
    Binding6 records[2];
} Snapshot;
static const uint8_t station[6]={2,0xab,0,0,0,1};
static const uint8_t address[16]={0x20,1,0xd,0xb8,0,1,0,0,0,0xab,0,0xff,0xfe,0,0,1};

static unsigned long seconds(void)
{
    struct timespec t;
    assert(!clock_gettime(CLOCK_REALTIME,&t));
    return t.tv_sec;
}

static struct ucred identity(int fd)
{
    struct ucred c;
    socklen_t len=sizeof c;
    assert(!getsockopt(fd,SOL_SOCKET,SO_PEERCRED,&c,&len) && len==sizeof c);
    return c;
}

#ifdef MODE_FEED_PRODUCER
void confirm_link(const unsigned char address[16],const void *challenge);

static void observe(Snapshot *s,unsigned pid,unsigned long long ticks,unsigned generation)
{
    assert(source_process(pid,ticks));
    LeaseSource src;
    FILE *file=source_open(&src,generation);
    assert(file);
    size_t size=fread(s->lease,1,sizeof s->lease,file);
    assert(size && size<sizeof s->lease && source_finish(&src));
    FILE *copy=fmemopen(s->lease,size,"r");
    LeaseTable table={0};
    unsigned long now=seconds();
    assert(copy && lease_update(&table,copy,0x0a170201,1,now)==LEASE_OK && !fclose(copy));
    const Lease *lease=lease_lookup(&table,station,now);
    assert(lease && lease->address==0x0a170202);
    confirm_link(address,&s->challenge);
    assert(source_process(pid,ticks) && seconds()<lease->expires);
    Binding6 *b=s->records;
    memcpy(b->address,address,sizeof address);
    memcpy(b->station,station,sizeof station);
    b->interface=if_nametoindex("eth1");
    b->origin=SLAAC_CONFIRMED;
    b->expires=now+10;
    b->confirmed=true;
}

/* Observe a real deadline without changing the guest clock or lease file.
 * The test driver owns its hold, never the independent forwarding guard. */
static void expire(unsigned pid,unsigned long long ticks)
{
    alarm(145);
    LeaseSource src;
    FILE *file=source_open(&src,2);
    LeaseTable table={0};
    unsigned long start=seconds();
    assert(file && lease_update(&table,file,0x0a170201,1,start)==LEASE_OK && source_finish(&src));
    const Lease *l=lease_lookup(&table,station,start);
    assert(l && l->address==0x0a170202 && l->expires>start+30 && l->expires<=start+120);
    uint64_t deadline=l->expires;
    while (seconds()<deadline) {
        assert(source_process(pid,ticks));
        usleep(100000);
    }
    assert(!lease_lookup(&table,station,seconds()) && source_process(pid,ticks));
    pid_t child=fork();
    assert(child>=0);
    if (!child) {
        assert(!setgroups(0,NULL) && !setgid(1501) && !setuid(1501));
        int fd=open("/tmp/mode-state/held",O_CREAT|O_EXCL|O_WRONLY|O_NOFOLLOW,0600);
        assert(fd>=0 && !close(fd));
        _exit(0);
    }
    int status;
    assert(waitpid(child,&status,0)==child && WIFEXITED(status) && !WEXITSTATUS(status));
    /* The retained row cannot regain authority after a fresh IPv6 response. */
    Challenge c;
    assert(getrandom(&c,sizeof c,0)==sizeof c);
    confirm_link(address,&c);
    assert(source_process(pid,ticks) && !lease_lookup(&table,station,seconds()));
    puts("PASS live dnsmasq deadline rejects retained lease despite fresh IPv6 reply");
}

int main(int argc,char **argv)
{
    assert((argc==3 || (argc==4 && (!strcmp(argv[3],"panel") || !strcmp(argv[3],"renew") || !strcmp(argv[3],"expiry")))) && getuid()==0 && !chdir("/tmp/mode-dhcp"));
    unsigned pid=strtoul(argv[1],NULL,10);
    unsigned long long ticks=strtoull(argv[2],NULL,10);
    const bool renewal=argc==4;
    if (renewal && !strcmp(argv[3],"expiry")) { expire(pid,ticks); return 0; }
    bool panel=renewal && !strcmp(argv[3],"panel");
    alarm(85);
    int listener=socket(AF_UNIX,SOCK_SEQPACKET,0);
    assert(listener>=0 && !bind(listener,(const void *)&addr,sizeof addr));
    assert(!chown(addr.sun_path,0,1501) && !chmod(addr.sun_path,0660) && !listen(listener,1));
    Challenge prior={0};
    pid_t previous=0;
    /* Boot, OpenWrt, failed change rollback, respawn, Kahaf. */
    for (int phase=0;phase<(panel ? 2 : renewal ? 1 : 5);phase++) {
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
        Snapshot live={.challenge=current};
        observe(&live,pid,ticks,renewal ? 2 : 1);
        for (int test=0;test<4;test++) {
            Snapshot s=live;
            if (test==0) s.challenge=prior;
            if (test==1) snprintf(s.lease,sizeof s.lease,"%lu 02:ab:00:00:00:01 10.23.2.2 * *\n",seconds());
            if (test==2) {
                s.records[1]=s.records[0];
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
    if (renewal) {
        assert(source_process(pid,ticks) && !unlink(addr.sun_path));
        if (panel) { puts("PASS panel switches both require fresh evidence"); return 0; }
        puts("PASS separate DHCP generation and fresh SLAAC response after source loss");
        return 0;
    }
    /* Leave the last lease on disk. A valid timestamp cannot substitute
     * for a living source with the same process start time. */
    assert(source_process(pid,ticks));
    FILE *ready=fopen("observed","wx");
    assert(ready && !fclose(ready));
    while (source_process(pid,ticks)) usleep(100000);
    assert(!unlink(addr.sun_path));
    LeaseSource src;
    FILE *file=source_open(&src,1);
    LeaseTable retained={0};
    assert(file && lease_update(&retained,file,0x0a170201,1,seconds())==LEASE_OK);
    assert(source_finish(&src));
    const Lease *stale=lease_lookup(&retained,station,seconds());
    assert(stale && stale->address==0x0a170202 && !source_process(pid,ticks));
    puts("PASS source loss invalidates the feed despite an unexpired DHCP lease");
    puts("PASS observed dnsmasq lease and SLAAC challenges across mode restart");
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
