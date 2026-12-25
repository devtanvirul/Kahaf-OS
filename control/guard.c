#define _GNU_SOURCE
/* A way back for one change at a time, in one configuration file or several.
 * The complete old files are kept on flash before a change. Unless the owner
 * confirms in time, they come back, also after a crash or a power cut. If
 * somebody else has changed one of them in the meantime, all are left alone. */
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
#ifndef FIREWALL_TOOL
#define FIREWALL_TOOL "/etc/init.d/firewall"
#endif
#ifndef PORTS_TOOL
#define PORTS_TOOL "/etc/init.d/kahaf-ports"
#endif
#ifndef PORTS_LOCK /* Written by ports/main.c, so the service was on since the start. */
#define PORTS_LOCK "/var/run/kahaf-ports.lock"
#endif
#ifndef GUARD_WINDOW
#define GUARD_WINDOW 120
#endif
#define AFTER KEEP_DIR "/after"
/* The same directory once its change is settled. */
#define DONE_DIR KEEP_DIR ".done"
enum { FILE_LIMIT=65536 };

/* In the order of their reloads, and the other way round for the way back: a
 * new network has its rules before it exists and until it is gone. */
static const struct { const char *name,*live,*before,*tool; } files[GUARD_FILES]={
    {"firewall",CONFIG_DIR "/firewall",KEEP_DIR "/firewall",FIREWALL_TOOL},
    {"network",CONFIG_DIR "/network",KEEP_DIR "/network",NETWORK_TOOL},
    {"dhcp",CONFIG_DIR "/dhcp",KEEP_DIR "/dhcp",DHCP_TOOL},
    {"wireless",CONFIG_DIR "/wireless",KEEP_DIR "/wireless",WIFI_TOOL}};
enum { GUARD_ALL=(1<<GUARD_FILES)-1 };
#define EACH(i,which) for (int i=0;i<GUARD_FILES;i++) if ((which)>>i&1)
static int pending;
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

bool guard_revision(int which,unsigned char out[8])
{
    uint64_t hash=14695981039346656037ULL;
    bool ok=true;
    EACH(f,which) {
        ssize_t n=load(files[f].live);
        ok&=n>=0;
        for (ssize_t i=0;i<n;i++) hash=(hash^file[i])*1099511628211ULL;
    }
    explicit_bzero(file,sizeof file);
    for (int i=0;i<8;i++) out[i]=(unsigned char)(hash>>(56-8*i));
    return ok;
}

static bool reload(int which,bool back)
{
    bool ok=true;
    for (int i=0;i<GUARD_FILES;i++) {
        int f=back ? GUARD_FILES-1-i : i;
        if (!(which>>f&1)) continue;
        char *const args[]={(char *)files[f].tool,"reload",NULL};
        ok&=run(args,NULL,NULL,0);
    }
    /* Whether this router gives out addresses decides if others are blocked. */
    char *const ports[]={PORTS_TOOL,"reload",NULL};
    if ((which&GUARD_DHCP) && !access(PORTS_LOCK,F_OK)) run(ports,NULL,NULL,0);
    return ok;
}

static bool synced(const char *dir)
{
    int fd=open(dir,O_RDONLY|O_DIRECTORY|O_CLOEXEC);
    bool ok=fd>=0 && !fsync(fd);
    if (fd>=0) close(fd);
    return ok;
}

/* The copies of a settled change can hold Wi-Fi keys. */
static void clean(void)
{
    static const char *const names[]={"after","network","firewall","dhcp","wireless",".kahaf.new"};
    char path[160];
    for (size_t i=0;i<sizeof names/sizeof *names;i++) {
        snprintf(path,sizeof path,DONE_DIR "/%s",names[i]);
        unlink(path);
    }
    rmdir(DONE_DIR);
}

/* One rename settles all files at once. Until then the change is not final. */
static bool forget(void)
{
    clean();
    if (rename(KEEP_DIR,DONE_DIR) || !synced(DONE_DIR "/..")) return false;
    pending=0;
    clean();
    return true;
}

static bool restore(void)
{
    unsigned char now[8];
    char names[64]="";
    EACH(f,pending) snprintf(names+strlen(names),sizeof names-strlen(names)," %s",files[f].name);
    if (!guard_revision(pending,now)) return false;
    if (load(AFTER)==8) {
        if (memcmp(now,file,8)) {
            fprintf(stderr,"kahaf-control:%s changed elsewhere, nothing restored\n",names);
            return forget();
        }
        /* From here on a power cut must lead to the old files, never to a mix. */
        if (unlink(AFTER) || !synced(KEEP_DIR)) return false;
    }
    bool ok=true;
    EACH(f,pending) {
        ssize_t n=load(files[f].before);
        ok=ok && n>=0 && save(CONFIG_DIR,files[f].live,file,(size_t)n);
        explicit_bzero(file,sizeof file);
    }
    if (!ok) return false;
    fprintf(stderr,"kahaf-control: earlier settings are back:%s\n",names);
    reload(pending,true);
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
    clean();
    EACH(f,GUARD_ALL) {
        if (!lstat(files[f].before,&st)) pending|=1<<f;
        else if (errno!=ENOENT) return false;
    }
    return !pending || attempt();
}

void guard_stop(void) { if (pending) restore(); }
void guard_tick(void) { if (pending && uptime()>=deadline) attempt(); }

int guard_wait(void)
{
    if (!pending) return -1;
    time_t left=deadline-uptime();
    return left<=0 ? 0 : (int)left*1000;
}

int guard_pending(int *seconds)
{
    time_t left=!pending ? 0 : deadline-uptime();
    *seconds=!pending ? 0 : left<1 ? 1 : left>255 ? 255 : (int)left;
    return pending;
}

bool guard_keep(void) { return pending && forget(); }
bool guard_undo(void) { return pending && attempt(); }

static bool editing(int which)
{
    bool found=false;
    EACH(f,which) found=found || unsaved(files[f].name);
    return found;
}

bool guard_busy(int which) { return pending || editing(which); }

bool guard_change(int which,const char *script,bool (*check)(const void *),const void *wanted)
{
    struct stat st;
    unsigned char now[8];
    if (pending || (mkdir(KEEP_DIR,0700) && errno!=EEXIST) || lstat(KEEP_DIR,&st) || !S_ISDIR(st.st_mode) ||
        st.st_uid || (st.st_mode&0077)) return false;
    pending=which;
    unlink(AFTER);
    bool ok=true;
    EACH(f,which) {
        ssize_t size=load(files[f].live);
        ok=ok && size>=0 && save(KEEP_DIR,files[f].before,file,(size_t)size);
        explicit_bzero(file,sizeof file);
    }
    if (!ok) { forget(); return false; }
    char *const batch[]={UCI,"-q","batch",NULL};
    /* Batch can report success for a line that it skipped. Read it back. */
    ok=run(batch,script,NULL,0) && !editing(which) && check(wanted) && guard_revision(which,now) &&
        save(KEEP_DIR,AFTER,now,8) && reload(which,false);
    if (ok) { deadline=uptime()+GUARD_WINDOW; return true; }
    EACH(f,which) {
        char *const undo[]={UCI,"-q","revert",(char *)files[f].name,NULL};
        run(undo,NULL,NULL,0);
    }
    attempt();
    return false;
}
