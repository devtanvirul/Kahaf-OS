#define _GNU_SOURCE
#include "credentials.h"
#include <errno.h>
#include <fcntl.h>
#include <openssl/crypto.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

#define FILE_NAME "admin.verifier"
_Static_assert(sizeof(Verifier)==48,"incompatible verifier");

static bool owned(struct stat st)
{
    return st.st_uid==geteuid() && !(st.st_mode & 0077);
}

int state_lock(const char *path)
{
    int dir=open(path,O_DIRECTORY|O_RDONLY|O_NOFOLLOW|O_CLOEXEC);
    if (dir<0) return -1;
    struct stat st;
    if (fstat(dir,&st) || !owned(st) || fchdir(dir)) {
        close(dir);
        return -1;
    }
    /* Use the same lock as the earlier host adapter during upgrades. */
    int lock=open(".lock",O_CREAT|O_RDWR|O_NOFOLLOW|O_CLOEXEC,0600);
    if (lock<0 || fstat(lock,&st) || !S_ISREG(st.st_mode) ||
        st.st_uid!=geteuid() || st.st_nlink!=1 || flock(lock,LOCK_EX|LOCK_NB)) {
        if (lock>=0) close(lock);
        close(dir);
        return -1;
    }
    /* Hold lock until process exit, including when the serving fd is closed. */
    return dir;
}

static bool regular(struct stat st)
{
    return owned(st) && S_ISREG(st.st_mode) && st.st_nlink==1;
}

bool load_verifier(Verifier *v)
{
    int fd=open(FILE_NAME,O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC);
    if (fd<0) return false;
    struct stat st;
    bool ok=!fstat(fd,&st) && regular(st) && st.st_size==(off_t)sizeof *v &&
            read(fd,v,sizeof *v)==(ssize_t)sizeof *v;
    close(fd);
    return ok;
}

static bool save(int dir, const Verifier *v)
{
    char tmp[]=".verifier.XXXXXX";
    int fd=mkstemp(tmp);
    if (fd<0) return false;
    bool ok=write(fd,v,sizeof *v)==(ssize_t)sizeof *v && !fsync(fd);
    if (close(fd) || !ok || rename(tmp,FILE_NAME)) {
        unlink(tmp);
        return false;
    }
    return !fsync(dir);
}

bool provision(int dir, const char *action)
{
    struct stat st;
    bool exists=!lstat(FILE_NAME,&st);
    if (exists ? !regular(st) : errno!=ENOENT) return false;
    if (!strcmp(action,"init")) {
        if (exists) return false;
    } else if (!strcmp(action,"rotate")) {
        if (!exists || st.st_size!=(off_t)sizeof(Verifier)) return false;
    } else if (strcmp(action,"recover")) return false;

    /* Offline operator supplies raw bytes over a private pipe, never argv. */
    if (fstat(STDIN_FILENO,&st) || !S_ISFIFO(st.st_mode)) return false;
    char password[257]={0};
    Verifier verifier={0};
    size_t n=fread(password,1,sizeof password,stdin);
    bool ok=n<sizeof password && !ferror(stdin) && feof(stdin) &&
        !memchr(password,0,n) && !admin_provision(password,&verifier);
    OPENSSL_cleanse(password,sizeof password);
    if (ok) ok=save(dir,&verifier);
    OPENSSL_cleanse(&verifier,sizeof verifier);
    return ok;
}
