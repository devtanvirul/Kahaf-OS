#define _GNU_SOURCE
/* A way back for one configuration file at a time. The complete old file is
 * kept on flash before a change. Unless the owner confirms in time, it comes
 * back, also after a crash or a power cut. A file that somebody else has
 * changed in the meantime is left alone. */
#include "guard.h"
#include "tool.h"
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#ifndef CONFIG_DIR
#define CONFIG_DIR "/etc/config"
#endif
/* Not below /etc/kahaf: that directory belongs to the service account. */
#ifndef KEEP_DIR
#define KEEP_DIR "/etc/kahaf-control"
#endif
#ifndef WIFI_TOOL
#define WIFI_TOOL "/sbin/wifi"
#endif
#ifndef DHCP_TOOL
#define DHCP_TOOL "/etc/init.d/dnsmasq"
#endif
#ifndef NETWORK_TOOL
#define NETWORK_TOOL "/etc/init.d/network"
#endif
#ifndef GUARD_WINDOW
#define GUARD_WINDOW 120
#endif
#define AFTER KEEP_DIR "/after"
enum { FILE_LIMIT=65536 };

static const struct { const char *name,*live,*before,*tool; } files[GUARD_FILES]={
    {"wireless",CONFIG_DIR "/wireless",KEEP_DIR "/wireless",WIFI_TOOL},
    {"dhcp",CONFIG_DIR "/dhcp",KEEP_DIR "/dhcp",DHCP_TOOL},
    {"network",CONFIG_DIR "/network",KEEP_DIR "/network",NETWORK_TOOL}};
static int pending=-1;
static time_t deadline;
static unsigned char file[FILE_LIMIT+1];

static time_t uptime(void)
{
    struct timespec now;
    clock_gettime(CLOCK_BOOTTIME,&now);
    return now.tv_sec;
}

/* Length of a private regular file of root, or -1. */
static ssize_t load(const char *path)
{
    struct stat st;
    ssize_t used=0,n=1;
    int fd=open(path,O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC);
    bool ok=fd>=0 && !fstat(fd,&st) && S_ISREG(st.st_mode) && !st.st_uid && !(st.st_mode&0022);
    while (ok && used<=FILE_LIMIT && (n=read(fd,file+used,(size_t)(FILE_LIMIT+1-used)))>0) used+=n;
    if (fd>=0) close(fd);
    return ok && !n && used<=FILE_LIMIT ? used : -1;
}

/* Either the complete new file or the old one survives a power cut. */
static bool save(const char *dir,const char *path,const unsigned char *data,size_t n)
{
    char temporary[128];
    snprintf(temporary,sizeof temporary,"%s/.kahaf.new",dir);
    unlink(temporary);
    int fd=open(temporary,O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW|O_CLOEXEC,0600);
    bool ok=fd>=0 && write(fd,data,n)==(ssize_t)n && !fsync(fd);
    if (fd>=0 && close(fd)) ok=false;
    if (!ok || rename(temporary,path)) { unlink(temporary); return false; }
    int parent=open(dir,O_RDONLY|O_DIRECTORY|O_CLOEXEC);
    ok=parent>=0 && !fsync(parent);
    if (parent>=0) close(parent);
    return ok;
}

bool guard_revision(enum GuardFile which,unsigned char out[8])
{
    ssize_t n=load(files[which].live);
    uint64_t hash=14695981039346656037ULL;
    for (ssize_t i=0;i<n;i++) hash=(hash^file[i])*1099511628211ULL;
    explicit_bzero(file,sizeof file);
    for (int i=0;i<8;i++) out[i]=(unsigned char)(hash>>(56-8*i));
    return n>=0;
}

static bool reload(int which)
{
    char *const args[]={(char *)files[which].tool,"reload",NULL};
    return run(args,NULL,NULL,0);
}

static bool forget(void)
{
    /* The copy goes last. As long as it exists, the change is not final. */
    bool ok=(!unlink(AFTER) || errno==ENOENT) && (!unlink(files[pending].before) || errno==ENOENT);
    int dir=open(KEEP_DIR,O_RDONLY|O_DIRECTORY|O_CLOEXEC);
    if (dir>=0) { if (fsync(dir)) ok=false; close(dir); }
    if (ok) { pending=-1; rmdir(KEEP_DIR); }
    return ok;
}

static bool restore(void)
{
    unsigned char now[8];
    const char *name=files[pending].name;
    if (!guard_revision(pending,now)) return false;
    if (load(AFTER)==8 && memcmp(now,file,8)) {
        fprintf(stderr,"kahaf-control: %s was changed elsewhere, nothing restored\n",name);
        return forget();
    }
    ssize_t n=load(files[pending].before);
    bool ok=n>=0 && save(CONFIG_DIR,files[pending].live,file,(size_t)n);
    explicit_bzero(file,sizeof file);
    if (!ok) return false;
    fprintf(stderr,"kahaf-control: earlier %s settings are back\n",name);
    reload(pending);
    return forget();
}

/* A full or broken flash must not turn the wait into a busy loop. */
static bool attempt(void)
{
    deadline=uptime()+10;
    return restore();
}

bool guard_start(void)
{
    struct stat st;
    for (int i=0;i<GUARD_FILES;i++) {
        if (lstat(files[i].before,&st)) {
            if (errno!=ENOENT) return false;
            continue;
        }
        pending=i;
        return attempt();
    }
    return true;
}

void guard_stop(void) { if (pending>=0) restore(); }
void guard_tick(void) { if (pending>=0 && uptime()>=deadline) attempt(); }

int guard_wait(void)
{
    if (pending<0) return -1;
    time_t left=deadline-uptime();
    return left<=0 ? 0 : (int)left*1000;
}

int guard_pending(int *seconds)
{
    time_t left=pending<0 ? 0 : deadline-uptime();
    *seconds=pending<0 ? 0 : left<1 ? 1 : left>255 ? 255 : (int)left;
    return pending;
}

bool guard_keep(void) { return pending>=0 && forget(); }
bool guard_undo(void) { return pending>=0 && attempt(); }

static bool editing(const char *name)
{
    char changes[64];
    char *const args[]={UCI,"-q","changes",(char *)name,NULL};
    return !run(args,NULL,changes,sizeof changes) || changes[0];
}

bool guard_busy(enum GuardFile which) { return pending>=0 || editing(files[which].name); }

bool guard_change(enum GuardFile which,const char *script,bool (*check)(const void *),const void *wanted)
{
    struct stat st;
    unsigned char now[8];
    const char *name=files[which].name;
    if (pending>=0 || (mkdir(KEEP_DIR,0700) && errno!=EEXIST) || lstat(KEEP_DIR,&st) || !S_ISDIR(st.st_mode) ||
        st.st_uid || (st.st_mode&0077)) return false;
    pending=(int)which;
    unlink(AFTER);
    ssize_t size=load(files[which].live);
    bool ok=size>=0 && save(KEEP_DIR,files[which].before,file,(size_t)size);
    explicit_bzero(file,sizeof file);
    if (!ok) { forget(); return false; }
    char *const batch[]={UCI,"-q","batch",NULL},*const undo[]={UCI,"-q","revert",(char *)name,NULL};
    /* Batch can report success for a line that it skipped. Read it back. */
    ok=run(batch,script,NULL,0) && !editing(name) && check(wanted) && guard_revision(which,now) &&
        save(KEEP_DIR,AFTER,now,8) && reload(which);
    if (ok) { deadline=uptime()+GUARD_WINDOW; return true; }
    run(undo,NULL,NULL,0);
    attempt();
    return false;
}
