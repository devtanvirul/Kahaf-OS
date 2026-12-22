#define _GNU_SOURCE
#include "traffic_state.h"
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

typedef struct { const char *name; char magic[8]; size_t size; } Kind;
static const Kind traffic={"traffic.state","KTRAFF1",sizeof(TrafficState)};
static const Kind access_kind={"policy.state","KPOLIC1",sizeof(AccessState)};
enum { LARGEST=128 };

static bool path(char out[108],const char *runtime,const char *name,const char *suffix)
{
    int n=snprintf(out,108,"%s/%s%s",runtime,name,suffix);
    return n>0 && n<108;
}

static bool save(const char *runtime,const Kind *k,const void *state)
{
    char temp[108],name[108];
    unsigned char r[8+LARGEST];
    if (!path(temp,runtime,k->name,".new") || !path(name,runtime,k->name,"")) return false;
    memcpy(r,k->magic,8);
    memcpy(r+8,state,k->size);
    int fd=open(temp,O_WRONLY|O_CREAT|O_TRUNC|O_NOFOLLOW|O_CLOEXEC,0600);
    if (fd<0) return false;
    bool ok=write(fd,r,8+k->size)==(ssize_t)(8+k->size);
    if (close(fd)) ok=false;
    if (ok && !rename(temp,name)) return true;
    unlink(temp);
    return false;
}

static bool load(const char *runtime,const Kind *k,void *state,int64_t *now)
{
    char name[108];
    struct stat st;
    struct timespec boot;
    unsigned char r[8+LARGEST];
    if (!path(name,runtime,k->name,"") || clock_gettime(CLOCK_BOOTTIME,&boot)) return false;
    int fd=open(name,O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC);
    if (fd<0) return false;
    bool ok=!fstat(fd,&st) && S_ISREG(st.st_mode) && st.st_uid==geteuid() &&
        !(st.st_mode&0077) && st.st_size==(off_t)(8+k->size) &&
        read(fd,r,8+k->size)==(ssize_t)(8+k->size) && !memcmp(r,k->magic,8);
    close(fd);
    if (ok) memcpy(state,r+8,k->size);
    *now=boot.tv_sec;
    return ok;
}

static void forget(const char *runtime,const Kind *k)
{
    char name[108];
    if (path(name,runtime,k->name,"")) unlink(name);
}

bool traffic_state_write(const char *runtime,const TrafficState *state) { return save(runtime,&traffic,state); }
void traffic_state_clear(const char *runtime) { forget(runtime,&traffic); }

void traffic_state_read(const char *runtime,TrafficState *out)
{
    TrafficState s;
    int64_t now;
    memset(out,0,sizeof *out);
    if (load(runtime,&traffic,&s,&now) && s.mode<=TRAFFIC_EMPTY && s.beat<=now &&
        now-s.beat<=TRAFFIC_STALE && s.stamp>=0) *out=s;
}

bool access_state_write(const char *runtime,const AccessState *state) { return save(runtime,&access_kind,state); }
void access_state_clear(const char *runtime) { forget(runtime,&access_kind); }

void access_state_read(const char *runtime,AccessState *out)
{
    AccessState s;
    int64_t now;
    memset(out,0,sizeof *out);
    if (!load(runtime,&access_kind,&s,&now)) return;
    if (s.mode==ACCESS_OFF || s.mode>=ACCESS_SILENT || s.installed>1 || s.beat>now ||
        now-s.beat>ACCESS_STALE) out->mode=ACCESS_SILENT;
    else *out=s;
}
