#define _GNU_SOURCE
#include "split.h"
#include "../policy/clock_rule.h"
#include <errno.h>
#include <grp.h>
#include <linux/capability.h>
#include <sys/prctl.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>

bool split_drop(uid_t uid,gid_t gid,bool network)
{
    for (int cap=0;cap<64;cap++) {
        if (network && cap==CAP_NET_ADMIN) continue;
        if (prctl(PR_CAPBSET_DROP,cap,0,0,0) && errno!=EINVAL) return false;
    }
    struct __user_cap_header_struct head={_LINUX_CAPABILITY_VERSION_3,0};
    struct __user_cap_data_struct data[2]={{0,0,0},{0,0,0}};
    if (network) data[0].effective=data[0].permitted=data[0].inheritable=1U<<CAP_NET_ADMIN;
    return !prctl(PR_SET_KEEPCAPS,network,0,0,0) && !setgroups(0,NULL) &&
        !setresgid(gid,gid,gid) && !setresuid(uid,uid,uid) && !syscall(SYS_capset,&head,data) &&
        (!network || !prctl(PR_CAP_AMBIENT,PR_CAP_AMBIENT_RAISE,CAP_NET_ADMIN,0,0)) &&
        !prctl(PR_SET_NO_NEW_PRIVS,1,0,0,0) && geteuid()==uid && getegid()==gid && setuid(0);
}

bool split_private(const char *path,uid_t uid,struct stat *st)
{
    return !lstat(path,st) && S_ISDIR(st->st_mode) && !(st->st_mode&0077) &&
        (uid==(uid_t)-1 || st->st_uid==uid);
}

bool split_clock(void *unused,int64_t *wall,int64_t *boot,bool *synced)
{
    (void)unused;
    struct timespec now,up;
    struct timex state={0};
    *synced=adjtimex(&state)>=0 && clock_rule(state.status);
    if (clock_gettime(CLOCK_REALTIME,&now) || clock_gettime(CLOCK_BOOTTIME,&up)) return false;
    *wall=now.tv_sec;
    *boot=up.tv_sec;
    return true;
}
