#define _GNU_SOURCE
#include "nft.h"
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <net/if_arp.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#ifndef NFT
#define NFT "/usr/sbin/nft"
#endif
enum { SECONDS=5 };

void nft_text(Text *t,const char *format,...)
{
    if (t->full) return;
    va_list args;
    va_start(args,format);
    int n=vsnprintf(t->data+t->used,t->size-t->used,format,args);
    va_end(args);
    if (n<0 || (size_t)n>=t->size-t->used) t->full=true;
    else t->used+=(size_t)n;
}

size_t nft_text_size(const Text *t) { return t->full ? t->size : t->used; }

void nft_text_addresses(Text *t,const char *table,const Addresses *a)
{
    char text[INET6_ADDRSTRLEN];
    for (size_t i=0;i<a->v4;i++)
        nft_text(t,"add element %s self4 { %s }\n",table,inet_ntop(AF_INET,a->a4[i],text,sizeof text));
    for (size_t i=0;i<a->v6;i++)
        nft_text(t,"add element %s self6 { %s }\n",table,inet_ntop(AF_INET6,a->a6[i],text,sizeof text));
}

uint64_t nft_digest(char *line)
{
    uint64_t sum=0;
    for (char *part=strtok(line,",{}");part;part=strtok(NULL,",{}")) {
        uint64_t hash=14695981039346656037ULL;
        while (*part==' ' || *part=='\t') part++;
        size_t n=strlen(part);
        while (n && (part[n-1]==' ' || part[n-1]=='\t')) n--;
        if (!n) continue;
        for (size_t i=0;i<n;i++) hash=(hash^(unsigned char)part[i])*1099511628211ULL;
        sum+=hash^(hash>>29);
    }
    return sum;
}

bool nft_offload(char *listing)
{
    for (char *line=listing;line;line=strchr(line,'\n')) {
        line+=strspn(line,"\n \t");
        if (!strncmp(line,"flowtable ",10)) return true;
    }
    return false;
}

static int64_t elapsed(void)
{
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC,&now);
    return now.tv_sec*1000LL+now.tv_nsec/1000000;
}

/* Fixed program and arguments, no shell, no inherited environment. Input and
 * output are bounded, and the child is killed at the deadline. */
static bool run(char *const args[],const char *input,size_t length,char *out,size_t size)
{
    int in[2]={-1,-1},result[2]={-1,-1};
    if (pipe2(in,O_CLOEXEC)) return false;
    if (pipe2(result,O_CLOEXEC)) { close(in[0]); close(in[1]); return false; }
    pid_t pid=fork();
    if (!pid) {
        sigset_t none;
        sigemptyset(&none);
        int quiet=open("/dev/null",O_WRONLY|O_CLOEXEC);
        char *const env[]={"PATH=/usr/sbin:/sbin","LC_ALL=C",NULL};
        if (quiet<0 || dup2(in[0],0)<0 || dup2(result[1],1)<0 || dup2(quiet,2)<0 ||
            signal(SIGPIPE,SIG_DFL)==SIG_ERR || sigprocmask(SIG_SETMASK,&none,NULL)) _exit(126);
        execve(NFT,args,env);
        _exit(127);
    }
    close(in[0]);
    close(result[1]);
    bool ok=pid>0 && !fcntl(in[1],F_SETFL,O_NONBLOCK) && !fcntl(result[0],F_SETFL,O_NONBLOCK);
    size_t sent=0,used=0;
    int64_t limit=elapsed()+SECONDS*1000;
    for (bool reading=true;ok && reading;) {
        if (sent==length && in[1]>=0) { close(in[1]); in[1]=-1; }
        struct pollfd p[]={{result[0],POLLIN,0},{in[1],POLLOUT,0}};
        int64_t left=limit-elapsed();
        int rc=left>0 ? poll(p,2,(int)left) : 0;
        if (rc<0 && errno==EINTR) continue;
        if (rc<=0) { ok=false; break; }
        if (p[1].revents) {
            ssize_t n=write(in[1],input+sent,length-sent);
            if (n>0) sent+=(size_t)n;
            else if (errno!=EAGAIN && errno!=EINTR) ok=false;
        }
        if (p[0].revents) {
            char spare[256];
            ssize_t n=out && used+1<size ? read(result[0],out+used,size-1-used)
                                         : read(result[0],spare,sizeof spare);
            if (!n) reading=false;
            else if (n<0) ok=errno==EAGAIN || errno==EINTR;
            else if (!out || used+1>=size) ok=false; /* More than one listing can hold. */
            else used+=(size_t)n;
        }
    }
    if (in[1]>=0) close(in[1]);
    close(result[0]);
    if (pid<=0) return false;
    int status=0;
    pid_t done;
    /* Output is closed, but still never wait for the exit without a limit. */
    while (!(done=waitpid(pid,&status,WNOHANG)) || (done<0 && errno==EINTR)) {
        if (!ok || elapsed()>=limit) { kill(pid,SIGKILL); ok=false; }
        usleep(1000);
    }
    if (out) out[used]=0;
    return ok && done==pid && WIFEXITED(status) && !WEXITSTATUS(status);
}

bool nft_apply(const char *text,size_t length)
{
    /* "-" means /dev/stdin, which a small system may lack. */
    char *input=access("/dev/stdin",F_OK) ? "/proc/self/fd/0" : "-";
    char *const args[]={NFT,"-f",input,NULL};
    return length<NFT_TEXT && run(args,text,length,NULL,0);
}

bool nft_remove(const char *table)
{
    /* Adding first makes the delete succeed when there is nothing to remove. */
    char text[128];
    int n=snprintf(text,sizeof text,"add table %s\ndelete table %s\n",table,table);
    return n>0 && (size_t)n<sizeof text && nft_apply(text,(size_t)n);
}

bool nft_list(const char *table,char out[NFT_TEXT])
{
    char family[16],name[48];
    if (sscanf(table,"%15s %47s",family,name)!=2) return false;
    char *const args[]={NFT,"-a","-nn","list","table",family,name,NULL};
    return run(args,NULL,0,out,NFT_TEXT);
}

bool nft_path(bool *offload)
{
    static char listing[NFT_TEXT];
    char *const args[]={NFT,"-nn","list","flowtables",NULL};
    if (!run(args,NULL,0,listing,sizeof listing)) return false;
    *offload=nft_offload(listing);
    return true;
}

bool nft_interface(const char *name)
{
    size_t n=strlen(name);
    if (!n || n>=IFNAMSIZ || strspn(name,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ"
        "0123456789_.-")!=n || name[0]=='.' || !if_nametoindex(name)) return false;
    char port[64];
    snprintf(port,sizeof port,"/sys/class/net/%s/brport",name);
    if (!access(port,F_OK)) return false;
    int fd=socket(AF_INET,SOCK_DGRAM|SOCK_CLOEXEC,0);
    struct ifreq r={0};
    memcpy(r.ifr_name,name,n);
    bool ok=fd>=0 && !ioctl(fd,SIOCGIFHWADDR,&r) && r.ifr_hwaddr.sa_family==ARPHRD_ETHER;
    if (fd>=0) close(fd);
    return ok;
}

static int order4(const void *a,const void *b) { return memcmp(a,b,4); }
static int order16(const void *a,const void *b) { return memcmp(a,b,16); }

bool nft_addresses(Addresses *out)
{
    struct ifaddrs *all=NULL;
    memset(out,0,sizeof *out);
    if (getifaddrs(&all)) return false;
    bool ok=true;
    for (struct ifaddrs *a=all;a && ok;a=a->ifa_next) {
        if (!a->ifa_addr) continue;
        bool six=a->ifa_addr->sa_family==AF_INET6;
        if (!six && a->ifa_addr->sa_family!=AF_INET) continue;
        size_t size=six ? 16 : 4,*count=six ? &out->v6 : &out->v4,i=0;
        unsigned char *rows=six ? *out->a6 : *out->a4;
        const void *from=six ? (void *)&((struct sockaddr_in6 *)(void *)a->ifa_addr)->sin6_addr
                             : (void *)&((struct sockaddr_in *)(void *)a->ifa_addr)->sin_addr;
        while (i<*count && memcmp(rows+i*size,from,size)) i++;
        if (i<*count) continue;
        if (*count==NFT_ADDRESSES) ok=false;
        else memcpy(rows+(*count)++*size,from,size);
    }
    freeifaddrs(all);
    /* Fixed order, so a comparison notices real changes only. */
    qsort(out->a4,out->v4,4,order4);
    qsort(out->a6,out->v6,16,order16);
    return ok;
}
