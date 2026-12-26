#define _GNU_SOURCE
#include "live_state.h"
#include <errno.h>
#include <fcntl.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/uio.h>
#include <time.h>
#include <unistd.h>

#define STATE "live.state"
#define WANT "live.want"
enum { HEAD=offsetof(LiveState,rows), LINGER=10000 };
static const char magic[8]="KLIVE01",asked[8]="KWANT01";
typedef struct { char magic[8]; int64_t beat; uint32_t interval,unused; } Want;
_Static_assert(sizeof(LiveRow)==32 && offsetof(LiveState,rows)==24 && sizeof(Want)==24,"no hidden bytes");

int64_t live_now(void)
{
    struct timespec t;
    return clock_gettime(CLOCK_BOOTTIME,&t) ? 0 : (int64_t)t.tv_sec*1000+t.tv_nsec/1000000;
}

static bool path(char out[108],const char *runtime,const char *name,const char *suffix)
{
    int n=snprintf(out,108,"%s/%s%s",runtime,name,suffix);
    return n>0 && n<108;
}

static bool save(const char *runtime,const char *file,struct iovec *parts,int count,size_t size)
{
    char temp[108],name[108];
    if (!path(temp,runtime,file,".new") || !path(name,runtime,file,"")) return false;
    int fd=open(temp,O_WRONLY|O_CREAT|O_TRUNC|O_NOFOLLOW|O_CLOEXEC,0600);
    if (fd<0) return false;
    bool ok=writev(fd,parts,count)==(ssize_t)size;
    if (close(fd)) ok=false;
    if (ok && !rename(temp,name)) return true;
    unlink(temp);
    return false;
}

static int private_file(const char *runtime,const char *file,struct stat *st)
{
    char name[108];
    int fd=path(name,runtime,file,"") ? open(name,O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC) : -1;
    if (fd<0) return -1;
    if (!fstat(fd,st) && S_ISREG(st->st_mode) && st->st_uid==geteuid() && !(st->st_mode&0077)) return fd;
    close(fd);
    return -1;
}

bool live_write(const char *runtime,const LiveState *s)
{
    size_t rows=s->count<=LIVE_MAX ? s->count*sizeof *s->rows : 0;
    struct iovec parts[]={{(void *)(uintptr_t)magic,8},{(void *)(uintptr_t)s,HEAD+rows}};
    return s->count<=LIVE_MAX && save(runtime,STATE,parts,2,8+HEAD+rows);
}

bool live_read(const char *runtime,LiveState *out)
{
    struct stat st;
    char head[8];
    int fd=private_file(runtime,STATE,&st);
    if (fd<0) return false;
    struct iovec parts[]={{head,8},{out,sizeof *out}};
    ssize_t n=readv(fd,parts,2);
    close(fd);
    return n>=8+HEAD && !memcmp(head,magic,8) && out->serial && out->count<=LIVE_MAX &&
        (size_t)n==8+HEAD+out->count*sizeof *out->rows && out->stamp>0;
}

void live_clear(const char *runtime)
{
    char name[108];
    if (path(name,runtime,STATE,"")) unlink(name);
}

bool live_want(const char *runtime,int interval)
{
    Want w={.beat=live_now(),.interval=(uint32_t)interval};
    memcpy(w.magic,asked,8);
    struct iovec part={&w,sizeof w};
    return save(runtime,WANT,&part,1,sizeof w);
}

/* Two missed requests end the readings. */
int live_wanted(const char *runtime)
{
    struct stat st;
    Want w;
    int fd=private_file(runtime,WANT,&st);
    if (fd<0) return 0;
    bool ok=st.st_size==sizeof w && read(fd,&w,sizeof w)==(ssize_t)sizeof w && !memcmp(w.magic,asked,8);
    close(fd);
    int64_t age=ok ? live_now()-w.beat : -1;
    return ok && w.interval>=LIVE_LEAST && w.interval<=LIVE_MOST && age>=0 &&
        age<=LINGER+2000*(int64_t)w.interval ? (int)w.interval : 0;
}
