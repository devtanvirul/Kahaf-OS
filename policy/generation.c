/* Boot-local grant IDs for the isolated mark lab. Run inside a private
 * directory on tmpfs. Only the boot launcher may initialize it, once.
 * A lost or invalid counter must stop publication, never reset in service. */
#define _GNU_SOURCE
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

typedef struct {
    char boot[36];
    uint32_t last,check;
} Counter;

static int reserve(int fd,Counter *state)
{
    Counter prior;
    struct stat st;
    if (flock(fd,LOCK_EX) || fstat(fd,&st) || !S_ISREG(st.st_mode) ||
        st.st_uid!=geteuid() || st.st_nlink!=1 || (st.st_mode&0077) ||
        st.st_size!=(off_t)sizeof prior ||
        pread(fd,&prior,sizeof prior,0)!=(ssize_t)sizeof prior ||
        memcmp(prior.boot,state->boot,sizeof prior.boot) ||
        prior.last!=~prior.check || prior.last>UINT16_MAX-2) return 1;
    state->last=prior.last+2;
    return 0;
}

int main(int argc,char **argv)
{
    struct stat dir;
    Counter state={0};
    if (argc!=2 || stat(".",&dir) || dir.st_uid!=geteuid() || (dir.st_mode&0077)) return 1;
    int boot=open("/proc/sys/kernel/random/boot_id",O_RDONLY);
    if (boot<0 || read(boot,state.boot,sizeof state.boot)!=sizeof state.boot || close(boot)) return 1;
    int init=!strcmp(argv[1],"init");
    if (!init && strcmp(argv[1],"reserve")) return 1;
    int fd=open("generation",O_RDWR|O_NOFOLLOW|O_NONBLOCK|(init?O_CREAT|O_EXCL:0),0600);
    if (fd<0 || (!init && reserve(fd,&state))) return 1;
    state.check=~state.last;
    if (pwrite(fd,&state,sizeof state,0)!=sizeof state || fsync(fd) || close(fd)) return 1;
    if (!init) printf("%u %u\n",state.last-1,state.last);
    return fflush(stdout)!=0;
}
