#define _GNU_SOURCE
#include "foreign.h"
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define NAME "ports.state"
static const char magic[8]="KPORTS1";
_Static_assert(sizeof(ForeignRow)==40 && sizeof(ForeignState)==16+40*FOREIGN_MAX,"no hidden bytes");

static bool path(char out[108],const char *runtime,const char *suffix)
{
    int n=snprintf(out,108,"%s/" NAME "%s",runtime,suffix);
    return n>0 && n<108;
}

bool foreign_write(const char *runtime,const ForeignState *state)
{
    char temp[108],name[108];
    unsigned char r[8+sizeof *state];
    if (!path(temp,runtime,".new") || !path(name,runtime,"")) return false;
    memcpy(r,magic,8);
    memcpy(r+8,state,sizeof *state);
    int fd=open(temp,O_WRONLY|O_CREAT|O_TRUNC|O_NOFOLLOW|O_CLOEXEC,0600);
    if (fd<0) return false;
    bool ok=write(fd,r,sizeof r)==(ssize_t)sizeof r;
    if (close(fd)) ok=false;
    if (ok && !rename(temp,name)) return true;
    unlink(temp);
    return false;
}

void foreign_read(const char *runtime,ForeignState *out)
{
    char name[108];
    struct stat st;
    struct timespec now;
    unsigned char r[8+sizeof *out];
    memset(out,0,sizeof *out);
    int fd=path(name,runtime,"") ? open(name,O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC) : -1;
    if (fd<0) return;
    bool ok=!clock_gettime(CLOCK_BOOTTIME,&now) && !fstat(fd,&st) && S_ISREG(st.st_mode) && st.st_uid==geteuid() &&
        !(st.st_mode&0077) && st.st_size==(off_t)sizeof r && read(fd,r,sizeof r)==(ssize_t)sizeof r && !memcmp(r,magic,8);
    close(fd);
    if (!ok) return;
    ForeignState s;
    memcpy(&s,r+8,sizeof s);
    ok=s.mode>FOREIGN_OFF && s.mode<=FOREIGN_FAILED && s.count<=FOREIGN_MAX && s.beat<=now.tv_sec && now.tv_sec-s.beat<=FOREIGN_STALE;
    for (size_t i=0;ok && i<s.count;i++)
        ok=s.rows[i].kind>=FOREIGN_DHCP && s.rows[i].kind<=FOREIGN_ADDRESS && s.rows[i].via<=2 && s.rows[i].last<=now.tv_sec &&
            !s.rows[i].port[FOREIGN_PORT];
    if (ok) *out=s;
}

void foreign_clear(const char *runtime)
{
    char name[108];
    if (path(name,runtime,"")) unlink(name);
}
