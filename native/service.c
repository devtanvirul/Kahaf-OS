#define _GNU_SOURCE
#include "service.h"
#include <errno.h>
#include <fcntl.h>
#include <openssl/crypto.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <sys/file.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

static volatile sig_atomic_t stopping;

static void terminate(int signo)
{
    (void)signo;
    stopping=1;
}

/* Exactly one bounded record per connection. Clients share one trusted service
 * identity, but still need a valid session and CSRF value for protected reads. */
static void request(int fd, Request handle, void *ctx)
{
    struct ucred peer;
    socklen_t len=sizeof peer;
    if (getsockopt(fd,SOL_SOCKET,SO_PEERCRED,&peer,&len) ||
        len!=sizeof peer || peer.uid!=geteuid() || peer.gid!=getegid()) return;
    struct pollfd p={.fd=fd,.events=POLLIN};
    if (poll(&p,1,1000)!=1 || !(p.revents&POLLIN) || stopping) return;
    unsigned char in[INPUT+1], out[OUTPUT]={0};
    ssize_t n=recv(fd,in,sizeof in,MSG_DONTWAIT);
    if (n>0 && n<=INPUT) {
        size_t bytes=handle(ctx,in,(size_t)n,out);
        if (bytes && bytes<=sizeof out)
            (void)send(fd,out,bytes,MSG_NOSIGNAL|MSG_DONTWAIT);
    }
    OPENSSL_cleanse(in,sizeof in);
    OPENSSL_cleanse(out,sizeof out);
}

static bool listener(int fd, const char *runtime, Request handle, void (*idle)(void *), void *ctx)
{
    struct sockaddr_un addr={.sun_family=AF_UNIX};
    int n=snprintf(addr.sun_path,sizeof addr.sun_path,"%s/control.sock",runtime);
    if (n<0 || (size_t)n>=sizeof addr.sun_path) return false;
    struct stat st;
    /* The runtime directory lock excludes any other instance during cleanup. */
    if (!lstat(addr.sun_path,&st)) {
        if (!S_ISSOCK(st.st_mode) || st.st_uid!=geteuid() ||
            st.st_nlink!=1 || unlink(addr.sun_path)) return false;
    } else if (errno!=ENOENT) return false;
    if (bind(fd,(struct sockaddr *)&addr,sizeof addr)) return false;
    bool ok=!chmod(addr.sun_path,0600) && !listen(fd,8);
    while (ok && !stopping) {
        struct pollfd p={.fd=fd,.events=POLLIN};
        int rc=poll(&p,1,500);
        if (!rc && idle) idle(ctx);
        if (!rc || (rc<0 && errno==EINTR)) continue;
        if (rc<0 || !(p.revents&POLLIN)) {
            ok=false;
            break;
        }
        int client=accept4(fd,NULL,NULL,SOCK_CLOEXEC|SOCK_NONBLOCK);
        if (client<0) {
            if (errno==EAGAIN || errno==EINTR || errno==ECONNABORTED) continue;
            ok=false;
            break;
        }
        request(client,handle,ctx);
        close(client);
    }
    return !unlink(addr.sun_path) && ok;
}

bool service_loop(const char *runtime, Request handle, void *ctx)
{
    return service_loop_idle(runtime,handle,NULL,ctx);
}

bool service_loop_idle(const char *runtime, Request handle, void (*idle)(void *), void *ctx)
{
    if (runtime[0]!='/' || !geteuid() || !getegid()) return false;
    struct sigaction sa={.sa_handler=terminate};
    sigemptyset(&sa.sa_mask);
    if (sigaction(SIGINT,&sa,NULL) || sigaction(SIGTERM,&sa,NULL)) return false;
    int dir=open(runtime,O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
    if (dir<0) return false;
    struct stat st;
    bool ok=false;
    if (!fstat(dir,&st) && st.st_uid==geteuid() && !(st.st_mode&0077) &&
        !flock(dir,LOCK_EX|LOCK_NB)) {
        int fd=socket(AF_UNIX,SOCK_SEQPACKET|SOCK_CLOEXEC|SOCK_NONBLOCK,0);
        if (fd>=0) {
            ok=listener(fd,runtime,handle,idle,ctx);
            close(fd);
        }
    }
    close(dir);
    return ok;
}
