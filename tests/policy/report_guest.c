#define _GNU_SOURCE
#include "../../native/panel/panel.h"
#include <assert.h>
#include <errno.h>
#include <grp.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>

#define STATE "/tmp/report-state"
#define RUN "/tmp/report-run"
#define ENDPOINT RUN "/control.sock"

static unsigned char request[101]={1}, reply[212], login[34]={1,1};
static const struct sockaddr_un addr={.sun_family=AF_UNIX,.sun_path=ENDPOINT};

static int dial(void)
{
    int fd=socket(AF_UNIX,SOCK_SEQPACKET|SOCK_CLOEXEC,0);
    assert(fd>=0);
    if (!connect(fd,(const struct sockaddr *)&addr,sizeof addr)) return fd;
    assert(errno==ECONNREFUSED || errno==ENOENT);
    close(fd);
    return -1;
}

static void exchange(const unsigned char *data,size_t size,int length,int status)
{
    int fd=dial();
    assert(fd>=0 && send(fd,data,size,MSG_NOSIGNAL)==(ssize_t)size);
    assert(recv(fd,reply,sizeof reply,MSG_TRUNC)==length && reply[0]==status);
    close(fd);
}

static pid_t start(void)
{
    pid_t child=fork();
    assert(child>=0);
    if (!child) {
        execl("/report-worker","report-worker",STATE,RUN,(char *)NULL);
        _exit(127);
    }
    for (int i=0;i<500;i++) {
        assert(waitpid(child,NULL,WNOHANG)==0);
        int fd=dial();
        if (fd>=0) {
            close(fd);
            struct stat st;
            assert(!lstat(ENDPOINT,&st) && S_ISSOCK(st.st_mode));
            assert((st.st_mode&0777)==0600 && st.st_uid==geteuid());
            return child;
        }
        usleep(20000);
    }
    abort();
}

static void fixture(void)
{
    FILE *secret=fopen("/report-secret","rb");
    assert(secret && fread(login+2,1,32,secret)==32 && !fclose(secret));
    int p[2],status;
    assert(!pipe(p));
    assert(write(p[1],login+2,32)==32);
    close(p[1]);
    pid_t child=fork();
    assert(child>=0);
    if (!child) {
        assert(dup2(p[0],0)==0);
        close(p[0]);
        execl("/report-check","report-check",STATE,(char *)NULL);
        _exit(127);
    }
    close(p[0]);
    assert(waitpid(child,&status,0)==child && WIFEXITED(status) && !WEXITSTATUS(status));
}

static void authenticate(void)
{
    exchange(login,sizeof login,65,0);
    memcpy(request+2,reply+1,64);
}

static void first(void)
{
    request[1]=5;
    request[73]=1;
    request[84]=1; /* Yesterday in Dhaka, with the VM RTC pinned to 1 January. */
    exchange(request,85,191,0);
    assert(reply[1]==3 && reply[2]==1);
    uint64_t up=0;
    for (int i=32;i<40;i++) up=up*256+reply[i];
    assert(up==UINT64_C(9007199254741014));
    memcpy(request+85,reply+3,16);
}

/* Use the same ticket as the raw directory walk. No second login. */
static void panel(int status)
{
    char cookie[90]="__Host-kahaf=",csrf[65],body[]="devices,1,0,0,1,";
    size_t prefix=strlen(cookie);
    for (int i=0;i<32;i++) {
        sprintf(cookie+prefix+2*i,"%02x",request[2+i]);
        sprintf(csrf+2*i,"%02x",request[34+i]);
    }
    char *response=NULL;
    size_t size=0;
    FILE *out=open_memstream(&response,&size);
    assert(out && !panel_request(out,"/api/usage",cookie,csrf,body,strlen(body)));
    assert(!fclose(out) && size && strstr(response,"Cache-Control: no-store"));
    int code=0;
    assert(sscanf(response,"HTTP/1.1 %d",&code)==1 && code==status);
    if (status==200) {
        assert(strstr(response,"\"total\":\"9007199254741084\""));
        assert(strstr(response,"\"id\":\"3\""));
    } else {
        assert(strstr(response,"Max-Age=0") && strstr(response,"\r\n\r\n{}"));
    }
    free(response);
}

static void stage(const char *name)
{
    char line[32];
    printf("REPORT_STAGE_%s\n",name);
    fflush(stdout);
    assert(fgets(line,sizeof line,stdin));
    line[strcspn(line,"\r\n")]=0;
    assert(!strcmp(line,name));
}

static void https_walk(pid_t worker)
{
    pid_t listener=fork();
    assert(listener>=0);
    if (!listener) {
        execl("/report-https","report-https","eth0","eth1","10.23.1.1",(char *)NULL);
        _exit(127);
    }
    int status;
    stage("READY");
    assert(!kill(worker,SIGKILL) && waitpid(worker,&status,0)==worker);
    assert(WIFSIGNALED(status) && WTERMSIG(status)==SIGKILL);
    stage("DOWN");
    worker=start();
    stage("RESTORED");
    assert(!kill(listener,SIGTERM) && waitpid(listener,&status,0)==listener);
    assert(WIFSIGNALED(status) && WTERMSIG(status)==SIGTERM);
    assert(!kill(worker,SIGTERM) && waitpid(worker,&status,0)==worker);
    assert(WIFEXITED(status) && !WEXITSTATUS(status));
}

int main(void)
{
    assert(getppid()==1 && !geteuid());
    alarm(155);
    umask(0077);
    assert(!mkdir(STATE,0700) && !mkdir(RUN,0700));
    assert(!chown(STATE,1500,1500) && !chown(RUN,1500,1500));
    assert(!setgroups(0,NULL) && !setgid(1500) && !setuid(1500));
    fixture();
    pid_t worker=start();
    exchange(request,2,1,4);
    request[1]=5;
    request[73]=1;
    exchange(request,85,1,2);
    authenticate();
    first();
    request[1]=3;
    request[73]=0;
    exchange(request,74,211,0);
    assert(reply[8]==1);
    request[1]=5;
    request[73]=1;
    exchange(request,101,191,0);
    assert(reply[1]==3 && reply[2]==1);
    memcpy(request+85,reply+3,16);
    int status;
    assert(!kill(worker,SIGKILL) && waitpid(worker,&status,0)==worker);
    assert(WIFSIGNALED(status) && WTERMSIG(status)==SIGKILL);
    assert(!access(ENDPOINT,F_OK) && dial()==-1);
    panel(503);
    worker=start();
    panel(403);
    exchange(request,101,1,2);
    authenticate();
    exchange(request,101,1,4);
    first();
    panel(200);
    request[1]=2;
    exchange(request,66,1,0);
    request[1]=5;
    exchange(request,101,1,2);
    panel(403);
    puts("PASS guest native report adapter, exact totals, unavailable worker and invalid sessions");
    assert(!kill(worker,SIGTERM) && waitpid(worker,&status,0)==worker);
    assert(WIFEXITED(status) && !WEXITSTATUS(status));
    assert(access(ENDPOINT,F_OK)==-1 && errno==ENOENT);
    https_walk(start());
    puts("PASS guest private reports, directory, crash recovery, stale ticket, cursor and logout");
}
