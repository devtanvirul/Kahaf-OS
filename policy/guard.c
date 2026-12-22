#define _GNU_SOURCE
#include "guard.h"
#include <errno.h>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

int store_guard(int milliseconds)
{
    /* Never use billing.db itself. Closing that descriptor would drop the
     * locks SQLite holds on it. This file is empty and is never removed. */
    int fd=open(".guard",O_RDWR|O_CREAT|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC,0600);
    if (fd<0) return -1;
    struct stat st;
    if (!fstat(fd,&st) && S_ISREG(st.st_mode) && st.st_uid==geteuid() &&
        !(st.st_mode&0077) && st.st_nlink==1) {
        for (;;milliseconds-=20) {
            if (!flock(fd,LOCK_EX|LOCK_NB)) return fd;
            if ((errno!=EWOULDBLOCK && errno!=EINTR) || milliseconds<=0) break;
            nanosleep(&(struct timespec){.tv_nsec=20000000},NULL);
        }
    }
    close(fd);
    return -1;
}
