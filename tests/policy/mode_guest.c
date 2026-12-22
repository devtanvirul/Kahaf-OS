/* Only in the disposable two-link guest. Never pass secrets in argv. */
#define _GNU_SOURCE
#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#define STATE "/tmp/mode-state"
#define SOCKET "/tmp/mode-run/control.sock"
static unsigned char ticket[64];

static int dial(void)
{
    int fd=socket(AF_UNIX,SOCK_SEQPACKET|SOCK_CLOEXEC,0);
    assert(fd>=0);
    struct sockaddr_un addr={.sun_family=AF_UNIX,.sun_path=SOCKET};
    if (!connect(fd,(void *)&addr,sizeof addr)) return fd;
    int e=errno;
    close(fd);
    errno=e;
    return -1;
}

static int exchange(unsigned op,unsigned revision,unsigned mode,unsigned char *out)
{
    unsigned char buf[75]={1,op};
    size_t n=66;
    if (op==1) {
        int file=open("/mode-secret",O_RDONLY|O_NOFOLLOW);
        assert(file>=0 && read(file,buf+2,48)==48 && !close(file));
        n=50;
    } else {
        memcpy(buf+2,ticket,sizeof ticket);
        if (op==3) {
            buf[73]=revision;
            buf[74]=mode;
            n=75;
        }
    }
    int fd=dial();
    assert(fd>=0 && send(fd,buf,n,MSG_NOSIGNAL)==(ssize_t)n);
    int rc=recv(fd,out,80,0);
    assert(!close(fd));
    return rc;
}

static void login_and_read(unsigned rev,unsigned mode)
{
    unsigned char reply[80],expected[10]={0};
    expected[8]=rev;
    expected[9]=mode;
    assert(exchange(1,0,0,reply)==65 && reply[0]==0);
    memcpy(ticket,reply+1,64);
    assert(exchange(2,0,0,reply)==10 && !memcmp(reply,expected,10));
}

static void flag(const char *name)
{
    int fd=open(name,O_CREAT|O_EXCL|O_WRONLY,0600);
    assert(fd>=0 && !close(fd));
}

int main(int argc,char **argv)
{
    assert(argc==2 && !getuid());
    unsigned uid=!strcmp(argv[1],"deny") ? 1500 : 1501;
    assert(!setgroups(0,NULL) && !setgid(uid) && !setuid(uid));
    if (uid==1500) {
        assert(dial()<0 && errno==EACCES);
        assert(access(STATE "/admin.verifier",R_OK)<0 && errno==EACCES);
        return 0;
    }
    if (!strcmp(argv[1],"init")) {
        execl("/mode-worker","mode-worker",STATE,"init",(char *)NULL);
        return 1;
    }
    assert(!chdir(STATE));
    alarm(55);
    if (!strcmp(argv[1],"renewed")) {
        login_and_read(2,0);
        assert(access("held",F_OK)<0 && errno==ENOENT);
        return 0;
    }
    if (!strcmp(argv[1],"offline")) {
        unsigned char result[80];
        login_and_read(2,0);
        assert(exchange(3,2,1,result)==1 && result[0]==4);
        assert(!access("held",F_OK));
        assert(exchange(2,0,0,result)==1 && result[0]==4);
        assert(exchange(1,0,0,result)==1 && result[0]==4);
        puts("PASS absent producer prevents switch and latches mode worker unavailable");
        return 0;
    }
    int old=atoi(argv[1]);
    assert(old>1);
    unsigned char reply[80];
    login_and_read(0,0);
    assert(exchange(3,0,1,reply)==1 && !reply[0]);
    flag("fail-once");
    assert(exchange(3,1,0,reply)==1 && reply[0]==3 && access("held",F_OK)<0);
    flag("interrupt");
    assert(exchange(3,1,0,reply)==0 && !access("held",F_OK));
    assert(!unlink("interrupt"));
    assert(puts("MODE_WORKER_DOWN")>=0 && !fflush(stdout));
    /* EOF on the request can precede teardown of the listening socket.
     * Wait for procd to reap the exact old process before probing its successor. */
    for (int i=0;i<100 && !kill(old,0);i++) usleep(50000);
    assert(kill(old,0)==-1 && errno==ESRCH);
    for (int i=0;i<300;i++) {
        int fd=dial();
        if (fd>=0) {
            struct ucred peer;
            socklen_t len=sizeof peer;
            assert(!getsockopt(fd,SOL_SOCKET,SO_PEERCRED,&peer,&len));
            assert(peer.uid==1501 && peer.gid==1501 && peer.pid>1 && peer.pid!=old);
            close(fd);
            assert(access("held",F_OK)<0 && errno==ENOENT);
            assert(exchange(2,0,0,reply)==1 && reply[0]==1);
            login_and_read(1,1);
            assert(exchange(3,0,0,reply)==1 && reply[0]==2);
            assert(exchange(3,1,0,reply)==1 && !reply[0]);
            login_and_read(2,0);
            puts("PASS mode respawn, stale ticket, retained revision and authenticated return");
            return 0;
        }
        assert(errno==ENOENT || errno==ECONNREFUSED);
        usleep(100000);
    }
    return 1;
}
