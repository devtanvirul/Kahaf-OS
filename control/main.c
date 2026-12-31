#define _GNU_SOURCE
/* kahaf control STATE
 *
 * The only way from the panel to the router configuration. It runs as root
 * because it writes /etc/config/kahaf, so it does as little as possible: it
 * turns three named options on or off and reloads the one service that
 * belongs to the option, and it edits Wi-Fi and DHCP of the customer
 * interface, the owner's personal Wi-Fi, one Wi-Fi for visitors and the internet connection with a way
 * back (wifi.c, radio.c, dhcp.c, guest.c, uplink.c, guard.c). It opens and
 * closes the pages of customer routers for the owner's tunnel (reach.c). It can also restart the router, at a planned time or on
 * request (schedule.c), and set how long usage history stays,
 * whether customer rules are paused and the speed that customers share
 * (setting.c). It hands a firmware file of the owner to the system's own
 * sysupgrade (firmware.c). It has no network socket and accepts only the
 * account that owns STATE. It cannot touch another option, file or service. */
#include "control.h"
#include "dhcp.h"
#include "firmware.h"
#include "guard.h"
#include "guest.h"
#include "radio.h"
#include "reach.h"
#include "schedule.h"
#include "setting.h"
#include "tool.h"
#include "uplink.h"
#include "wifi.h"
#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

#ifndef INIT_DIR
#define INIT_DIR "/etc/init.d"
#endif
#define KEY "kahaf.main."

static const char *const names[CONTROL_OPTIONS]={"traffic","portal","policy"};
static volatile sig_atomic_t stopped;
static void stop(int s) { (void)s; stopped=1; }

/* The words that config_get_bool accepts. */
static bool enabled(const char *option)
{
    char v[64];
    char key[48];
    snprintf(key,sizeof key,KEY "%s",option);
    get(key,v);
    return !strcmp(v,"1") || !strcmp(v,"on") || !strcmp(v,"true") || !strcmp(v,"yes") || !strcmp(v,"enabled");
}

static bool usable(int option)
{
    char customer[64],management[64],address[64];
    get(KEY "customer",customer);
    get(KEY "management",management);
    if (!customer[0] || !management[0] || !strcmp(customer,management) || !strcmp(customer,"lo")) return false;
    if (option!=CONTROL_PORTAL) return true;
    get(KEY "customer_address",address);
    return address[0]!=0;
}

static void state(unsigned char out[CONTROL_REPLY])
{
    out[2]=out[3]=0;
    for (int i=0;i<CONTROL_OPTIONS;i++) {
        if (enabled(names[i])) out[2]|=(unsigned char)(1<<i);
        if (usable(i)) out[3]|=(unsigned char)(1<<i);
    }
    out[4]=unsaved("kahaf");
}

static enum ControlResult change(int option,bool on,bool seen)
{
    unsigned char now[CONTROL_REPLY];
    state(now);
    if (!!(now[2]&(1<<option))!=seen) return CONTROL_STALE;
    /* A commit would also save changes that somebody else has prepared. */
    if (now[4]) return CONTROL_WAITING;
    if (on && !(now[3]&(1<<option))) return CONTROL_NOT_READY;
    if (on==seen) return CONTROL_OK;
    char value[48],script[128];
    snprintf(value,sizeof value,KEY "%s=%d",names[option],on);
    snprintf(script,sizeof script,INIT_DIR "/kahaf-%s",names[option]);
    char *const set[]={UCI,"-q","set",value,NULL},*const commit[]={UCI,"-q","commit","kahaf",NULL};
    char *const undo[]={UCI,"-q","revert","kahaf",NULL},*const reload[]={script,"reload",NULL};
    if (!run(set,NULL,NULL,0) || !run(commit,NULL,NULL,0)) {
        run(undo,NULL,NULL,0);
        return CONTROL_FAILED;
    }
    /* Access enforcement leads blocked devices to the notice page. */
    char *const follow[]={INIT_DIR "/kahaf-policy","reload",NULL};
    bool followed=option!=CONTROL_PORTAL || run(follow,NULL,NULL,0);
    /* Without its reload the saved value counts only after a restart. */
    return run(reload,NULL,NULL,0) && followed && enabled(names[option])==on ? CONTROL_OK : CONTROL_FAILED;
}

static void serve(int fd,uid_t uid)
{
    struct ucred peer;
    socklen_t size=sizeof peer;
    struct timeval limit={.tv_sec=2};
    unsigned char in[UPLINK_REQUEST+1],out[UPLINK_REPLY]={0};
    size_t length=CONTROL_REPLY;
    if (getsockopt(fd,SOL_SOCKET,SO_PEERCRED,&peer,&size) || peer.uid!=uid ||
        setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&limit,sizeof limit)) return;
    ssize_t n=recv(fd,in,sizeof in,0);
    if (n==WIFI_REQUEST && ((in[0]>=WIFI_READ && in[0]<=WIFI_UNDO) || (in[0]>=HOME_READ && in[0]<=HOME_ADD))) {
        length=WIFI_REPLY;
        if (enabled("network")) wifi_request(in,out);
        else out[1]=WIFI_ABSENT;
        explicit_bzero(in,sizeof in);
    } else if (n==RADIO_REQUEST && (in[0]==RADIO_READ || in[0]==RADIO_SET)) {
        length=RADIO_REPLY;
        if (enabled("network")) radio_request(in,out);
        else out[1]=WIFI_ABSENT;
    } else if (n==GUEST_REQUEST && in[0]>=GUEST_READ && in[0]<=GUEST_UNDO) {
        length=GUEST_REPLY;
        if (enabled("network")) guest_request(in,out);
        else out[1]=WIFI_ABSENT;
        explicit_bzero(in,sizeof in);
    } else if (n==DHCP_REQUEST && in[0]>=DHCP_READ && in[0]<=DHCP_UNDO) {
        length=DHCP_REPLY;
        if (enabled("network")) dhcp_request(in,out);
        else out[1]=WIFI_ABSENT;
    } else if (n==UPLINK_REQUEST && in[0]>=UPLINK_READ && in[0]<=UPLINK_UNDO) {
        length=UPLINK_REPLY;
        uplink_request(in,out);
        explicit_bzero(in,sizeof in);
    } else if (n==SCHEDULE_REQUEST && in[0]>=SCHEDULE_READ && in[0]<=SCHEDULE_NOW) {
        length=SCHEDULE_REPLY;
        schedule_request(in,out);
    } else if (n==LINE_REQUEST && (in[0]==LINE_READ || in[0]==LINE_SET)) {
        length=LINE_REPLY;
        line_request(in,out);
    } else if (n==KEEP_REQUEST && (in[0]==KEEP_READ || in[0]==KEEP_SET)) {
        length=KEEP_REPLY;
        keep_request(in,out);
    } else if (n==KEEP_REQUEST && (in[0]==MODE_READ || in[0]==MODE_SET)) {
        length=KEEP_REPLY;
        mode_request(in,out);
    } else if (n==KEEP_REQUEST && (in[0]==REACH_READ || in[0]==REACH_SET)) {
        length=REACH_REPLY;
        if (enabled("network")) reach_request(in,out);
        else out[1]=WIFI_ABSENT;
    } else if (n==FIRMWARE_REQUEST && in[0]>=FIRMWARE_READ && in[0]<=FIRMWARE_DROP) {
        length=FIRMWARE_REPLY;
        firmware_request(in,out);
    } else if (n==4 && in[0]==CONTROL_SET && in[1]<CONTROL_OPTIONS && in[2]<2 && in[3]<2) {
        out[1]=(unsigned char)change(in[1],in[2],in[3]);
        fprintf(stderr,"kahaf-control: %s %s: result %u\n",names[in[1]],in[2] ? "on" : "off",out[1]);
    } else if (n!=1 || in[0]!=CONTROL_READ) out[1]=CONTROL_REFUSED;
    if (length==CONTROL_REPLY && out[1]!=CONTROL_REFUSED) state(out);
    (void)!send(fd,out,length,MSG_NOSIGNAL);
}

int main(int argc,char **argv)
{
    struct stat st;
    /* The gate can be closed while a change still waits for its answer. */
    if (argc==2 && !strcmp(argv[1],"recover") && !geteuid()) return guard_start() ? 0 : 1;
    if (argc!=2 || argv[1][0]!='/' || geteuid() || lstat(argv[1],&st) || !S_ISDIR(st.st_mode) ||
        (st.st_mode&0077) || !st.st_uid || !st.st_gid || chdir("/")) {
        fprintf(stderr,"kahaf-control: needs root and private state\n");
        return 1;
    }
    umask(0077);
    firmware_owner(st.st_uid);
    struct stat dir;
    struct sockaddr_un addr={.sun_family=AF_UNIX,.sun_path=CONTROL_SOCKET};
    if ((mkdir(CONTROL_DIR,0700) && errno!=EEXIST) || lstat(CONTROL_DIR,&dir) || !S_ISDIR(dir.st_mode) ||
        dir.st_uid || chown(CONTROL_DIR,0,st.st_gid) || chmod(CONTROL_DIR,0710)) return 1;
    int fd=socket(AF_UNIX,SOCK_SEQPACKET|SOCK_CLOEXEC,0);
    /* A second helper finds the first one answering and leaves. */
    if (fd<0 || !connect(fd,(struct sockaddr *)&addr,sizeof addr)) return 1;
    close(fd);
    unlink(CONTROL_SOCKET);
    fd=socket(AF_UNIX,SOCK_SEQPACKET|SOCK_CLOEXEC,0);
    if (fd<0 || bind(fd,(struct sockaddr *)&addr,sizeof addr) || chown(CONTROL_SOCKET,0,st.st_gid) ||
        chmod(CONTROL_SOCKET,0660) || listen(fd,4)) return 1;
    struct sigaction end={.sa_handler=stop};
    signal(SIGPIPE,SIG_IGN);
    /* Signals arrive only inside ppoll, so none is missed and no change is cut short. */
    sigset_t quiet,normal;
    sigemptyset(&quiet);
    sigaddset(&quiet,SIGTERM);
    sigaddset(&quiet,SIGINT);
    sigprocmask(SIG_BLOCK,&quiet,&normal);
    sigaction(SIGTERM,&end,NULL);
    sigaction(SIGINT,&end,NULL);
    prctl(PR_SET_NO_NEW_PRIVS,1,0,0,0);
    if (!guard_start()) fprintf(stderr,"kahaf-control: earlier network settings could not be restored yet\n");
    while (!stopped) {
        struct pollfd ready={fd,POLLIN,0};
        int wait=guard_wait(),other=schedule_wait();
        if (wait<0 || (other>=0 && other<wait)) wait=other;
        other=firmware_wait();
        if (wait<0 || (other>=0 && other<wait)) wait=other;
        struct timespec limit={wait/1000,wait%1000*1000000L};
        int n=ppoll(&ready,1,wait<0 ? NULL : &limit,&normal);
        if (n<0 && errno!=EINTR) break;
        guard_tick();
        if (stopped) break;
        schedule_tick();
        firmware_tick();
        if (n<=0) continue;
        int peer=accept4(fd,NULL,NULL,SOCK_CLOEXEC);
        if (peer<0) { if (errno==EINTR || errno==ECONNABORTED) continue; break; }
        serve(peer,st.st_uid);
        close(peer);
    }
    unlink(CONTROL_SOCKET);
    rmdir(CONTROL_DIR);
    guard_stop();
    return stopped ? 0 : 1;
}
