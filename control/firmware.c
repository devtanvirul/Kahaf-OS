#define _GNU_SOURCE
/* Writes a firmware file that the owner sent through the panel. It does what
 * LuCI does with "Keep settings" ticked: the system's own sysupgrade tests the
 * file and writes it. There is no way here to force a file that the system
 * refuses, to drop the settings or to name another file.
 *
 * The panel leaves the file in its private runtime directory. A check moves it
 * into a directory that only root can change, so what is written later is what
 * was tested. The owner confirms its SHA-256. */
#include "firmware.h"
#include "control.h"
#include "guard.h"
#include "tool.h"
#include <errno.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#ifndef FIRMWARE_INBOX
#define FIRMWARE_INBOX "/var/run/kahaf-admin/firmware.bin"
#endif
#ifndef FIRMWARE_DIR
#define FIRMWARE_DIR "/tmp/kahaf-firmware"
#endif
#ifndef SYSUPGRADE
#define SYSUPGRADE "/sbin/sysupgrade"
#endif
#ifndef SHA256SUM
#define SHA256SUM "/usr/bin/sha256sum"
#endif
#ifndef INIT_DIR
#define INIT_DIR "/etc/init.d"
#endif
#define IMAGE FIRMWARE_DIR "/image.bin"
/* DELAY lets the answer reach the browser before the panel stops. */
enum { DELAY=2000, TEST_SECONDS=60, WRITE_SECONDS=240 };

static uid_t owner;
static unsigned char phase,hash[32];
static uint32_t size;
static long long due;

static long long now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC,&t);
    return (long long)t.tv_sec*1000+t.tv_nsec/1000000;
}

void firmware_owner(uid_t uid) { owner=uid; }

static void drop(void)
{
    unlink(IMAGE);
    rmdir(FIRMWARE_DIR);
    memset(hash,0,sizeof hash);
    size=0;
    phase=FIRMWARE_NONE;
}

/* The directory of the inbox belongs to the panel, so the file in it can be
 * anything. Only a plain file of the panel's account is read, and only once. */
static bool move(void)
{
    struct stat st;
    char buf[65536];
    int in=open(FIRMWARE_INBOX,O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC),out=-1;
    bool ok=in>=0 && !fstat(in,&st) && S_ISREG(st.st_mode) && st.st_uid==owner && st.st_nlink==1 &&
        st.st_size>=FIRMWARE_LEAST && st.st_size<=FIRMWARE_MOST;
    ok=ok && !mkdir(FIRMWARE_DIR,0700) && (out=open(IMAGE,O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW|O_CLOEXEC,0600))>=0;
    /* The name goes first. The memory comes back when both files are closed. */
    if (in>=0) unlink(FIRMWARE_INBOX);
    ssize_t n=0;
    size=0;
    while (ok && (n=read(in,buf,sizeof buf))>0) {
        size+=(uint32_t)n;
        ok=size<=FIRMWARE_MOST && write(out,buf,(size_t)n)==n;
    }
    ok=ok && !n && size==(uint32_t)st.st_size;
    if (in>=0) close(in);
    if (out>=0 && close(out)) ok=false;
    return ok;
}

static bool digest(unsigned char out[32])
{
    char text[128];
    char *const args[]={SHA256SUM,IMAGE,NULL};
    if (!run_for(args,NULL,text,sizeof text,TEST_SECONDS) || strspn(text,"0123456789abcdef")!=64) return false;
    for (int i=0;i<32;i++) {
        unsigned v;
        if (sscanf(text+2*i,"%2x",&v)!=1) return false;
        out[i]=(unsigned char)v;
    }
    return true;
}

static enum ControlResult check(void)
{
    char *const test[]={SYSUPGRADE,"-T",IMAGE,NULL};
    drop();
    if (!move() || !digest(hash)) { drop(); return CONTROL_FAILED; }
    if (!run_for(test,NULL,NULL,0,TEST_SECONDS)) { drop(); return CONTROL_REFUSED; }
    phase=FIRMWARE_READY;
    return CONTROL_OK;
}

static enum ControlResult begin(const unsigned char *seen)
{
    int left;
    unsigned char again[32];
    if (phase!=FIRMWARE_READY) return CONTROL_NOT_READY;
    if (memcmp(seen,hash,sizeof hash) || !digest(again) || memcmp(again,hash,sizeof hash)) return CONTROL_STALE;
    /* A network change without an answer would be saved as if it were right. */
    if (guard_pending(&left)) return CONTROL_WAITING;
    phase=FIRMWARE_WRITING;
    due=now()+DELAY;
    return CONTROL_OK;
}

void firmware_request(const unsigned char *in,unsigned char *out)
{
    enum ControlResult result=CONTROL_OK;
    if (in[0]!=FIRMWARE_READ && phase==FIRMWARE_WRITING) result=CONTROL_WAITING;
    else if (in[0]==FIRMWARE_CHECK) result=check();
    else if (in[0]==FIRMWARE_WRITE) result=begin(in+1);
    else if (in[0]==FIRMWARE_DROP) { unlink(FIRMWARE_INBOX); drop(); }
    if (in[0]!=FIRMWARE_READ) fprintf(stderr,"kahaf-control: firmware request %u: result %d\n",in[0],result);
    out[1]=(unsigned char)result;
    out[2]=phase;
    for (int i=0;i<4;i++) out[3+i]=(unsigned char)(size>>(24-8*i));
    memcpy(out+7,hash,sizeof hash);
}

int firmware_wait(void)
{
    if (phase!=FIRMWARE_WRITING || !due) return -1;
    long long left=due-now();
    return left>0 ? (int)left : 0;
}

/* The records are closed before sysupgrade copies them, so the copy is whole.
 * If it does not write, everything starts again. When it does, the system ends
 * all programs, this one too. */
void firmware_tick(void)
{
    static const char *const writers[]={"kahaf-bot","kahaf-traffic","kahaf"};
    if (firmware_wait()) return;
    due=0;
    fprintf(stderr,"kahaf-control: writing the firmware, settings and records stay\n");
    for (size_t i=0;i<sizeof writers/sizeof *writers;i++) {
        char script[128];
        snprintf(script,sizeof script,INIT_DIR "/%s",writers[i]);
        char *const stop[]={script,"stop",NULL};
        run(stop,NULL,NULL,0);
    }
    char *const args[]={SYSUPGRADE,IMAGE,NULL};
    if (run_for(args,NULL,NULL,0,WRITE_SECONDS)) return;
    fprintf(stderr,"kahaf-control: the system did not write the firmware\n");
    drop();
    phase=FIRMWARE_BROKEN;
    for (size_t i=sizeof writers/sizeof *writers;i--;) {
        char script[128];
        snprintf(script,sizeof script,INIT_DIR "/%s",writers[i]);
        char *const start[]={script,"start",NULL};
        run(start,NULL,NULL,0);
    }
}
