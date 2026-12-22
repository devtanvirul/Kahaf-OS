#define _GNU_SOURCE
#include "traffic_state.h"
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define NAME "traffic.state"
static const char magic[8]="KTRAFF1";
typedef struct { char magic[8]; TrafficState state; } Record;

static bool path(char out[108],const char *runtime,const char *suffix)
{
    int n=snprintf(out,108,"%s/" NAME "%s",runtime,suffix);
    return n>0 && n<108;
}

bool traffic_state_write(const char *runtime,const TrafficState *state)
{
    char temp[108],name[108];
    if (!path(temp,runtime,".new") || !path(name,runtime,"")) return false;
    Record r={.state=*state};
    memcpy(r.magic,magic,sizeof magic);
    int fd=open(temp,O_WRONLY|O_CREAT|O_TRUNC|O_NOFOLLOW|O_CLOEXEC,0600);
    if (fd<0) return false;
    bool ok=write(fd,&r,sizeof r)==(ssize_t)sizeof r;
    if (close(fd)) ok=false;
    if (ok && !rename(temp,name)) return true;
    unlink(temp);
    return false;
}

void traffic_state_read(const char *runtime,TrafficState *out)
{
    memset(out,0,sizeof *out);
    char name[108];
    struct stat st;
    struct timespec now;
    Record r;
    if (!path(name,runtime,"") || clock_gettime(CLOCK_BOOTTIME,&now)) return;
    int fd=open(name,O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC);
    if (fd<0) return;
    bool ok=!fstat(fd,&st) && S_ISREG(st.st_mode) && st.st_uid==geteuid() &&
        !(st.st_mode&0077) && st.st_size==(off_t)sizeof r &&
        read(fd,&r,sizeof r)==(ssize_t)sizeof r && !memcmp(r.magic,magic,sizeof magic);
    close(fd);
    if (ok && r.state.mode<=TRAFFIC_EMPTY && r.state.beat<=now.tv_sec &&
        now.tv_sec-r.state.beat<=TRAFFIC_STALE && r.state.stamp>=0) *out=r.state;
}

void traffic_state_clear(const char *runtime)
{
    char name[108];
    if (path(name,runtime,"")) unlink(name);
}
