#define _GNU_SOURCE
#include "backups.h"
#include "guard.h"
#include "../backend/snapshot.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>

#define FRESH "backup-new"
#define NEXT "restore-next"
#define PRIOR "restore-prior"
#define UNDO "before-restore"
static const char *names[]={"","backup-1","backup-2","backup-3",UNDO};

static bool absent(const char *path)
{
    struct stat st;
    return lstat(path,&st) && errno==ENOENT;
}

static bool sync_dir(const char *path)
{
    int fd=open(path,O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
    if (fd<0) return false;
    int rc=fsync(fd);
    return !close(fd) && !rc;
}

/* Only the two names SQLite and the snapshot code create. Anything else
 * makes rmdir fail and is left in place for inspection. */
static bool discard(const char *name)
{
    if (absent(name)) return true;
    const char *files[]={"ledger.db-journal","ledger.db"};
    for (size_t i=0;i<2;i++) {
        char path[64];
        snprintf(path,sizeof path,"%s/%s",name,files[i]);
        if (unlink(path) && errno!=ENOENT) return false;
    }
    return !rmdir(name) && sync_dir(".");
}

static bool move(const char *from,const char *to)
{
    return !renameat2(AT_FDCWD,from,AT_FDCWD,to,RENAME_NOREPLACE) && sync_dir(".");
}

/* FRESH is complete once it is visible. Close the first gap, dropping the
 * oldest only if every slot is full. Safe to repeat after any interruption. */
static bool rotate(void)
{
    if (absent(FRESH)) return true;
    int gap=1;
    while (gap<BACKUP_SLOTS && !absent(names[gap])) gap++;
    if (!discard(names[gap])) return false;
    for (;gap>1;gap--) if (!move(names[gap-1],names[gap])) return false;
    return move(FRESH,names[1]);
}

/* An abrupt stop can leave the hidden work directory of a snapshot. It was
 * never published, so no slot can refer to it. */
static bool sweep(void)
{
    DIR *dir=opendir(".");
    if (!dir) return false;
    bool ok=true;
    struct dirent *entry;
    while (ok && (entry=readdir(dir)))
        if (!strncmp(entry->d_name,".stage-",7) && strlen(entry->d_name)==13)
            ok=discard(entry->d_name);
    return !closedir(dir) && ok;
}

/* NEXT is staged before PRIOR. Moving its file over the live store is the
 * commit point, so PRIOR without that file means the restore happened. */
bool backups_settle(void)
{
    if (!absent(PRIOR)) {
        if (!absent(NEXT "/ledger.db")) {
            if (!discard(PRIOR)) return false;
        } else if (!discard(UNDO) || !move(PRIOR,UNDO)) return false;
    }
    return discard(NEXT) && rotate() && sweep();
}

bool backup_path(int slot,char out[64])
{
    if (slot<1 || slot>BACKUP_UNDO) return false;
    struct stat dir,file;
    snprintf(out,64,"%s/ledger.db",names[slot]);
    return !lstat(names[slot],&dir) && S_ISDIR(dir.st_mode) && dir.st_uid==geteuid() &&
        !(dir.st_mode&0077) && !lstat(out,&file) && S_ISREG(file.st_mode) &&
        file.st_uid==geteuid() && !(file.st_mode&0077) && file.st_nlink==1;
}

void backups_list(BackupInfo out[BACKUP_UNDO])
{
    memset(out,0,BACKUP_UNDO*sizeof *out);
    for (int i=1;i<=BACKUP_UNDO;i++) {
        char path[64];
        struct stat st;
        if (backup_path(i,path) && !lstat(path,&st) && st.st_mtime>0) {
            out[i-1].saved=st.st_mtime;
            out[i-1].bytes=st.st_size;
        }
    }
}

/* Leave room for the live journal. This is a check, not a reservation. */
static bool room(const char *path,unsigned copies)
{
    struct stat st;
    struct statvfs fs;
    if (lstat(path,&st) || statvfs(".",&fs)) return false;
    uint64_t need=((uint64_t)st.st_size+65536)*(copies+1);
    return fs.f_frsize && (uint64_t)fs.f_bavail>need/fs.f_frsize;
}

int backup_create(sqlite3 *live,const char *path)
{
    if (!backups_settle() || !room(path,1)) return DB_ERROR;
    int rc=ledger_snapshot(live,FRESH);
    if (rc) return rc;
    return rotate() ? OK : DB_ERROR;
}

int backup_restore(sqlite3 **live,const char *path,int slot)
{
    char source[64],journal[80];
    /* Hold off a portal acknowledgment until the new file is in place. */
    int guard=store_guard(3000);
    int rc=guard<0 ? DB_ERROR : BAD_INPUT;
    if (guard>=0 && backup_path(slot,source)) {
        rc=DB_ERROR;
        if (backups_settle() && room(path,2)) {
            rc=ledger_recover(*live,names[slot],NEXT);
            if (!rc) rc=ledger_snapshot(*live,PRIOR);
        }
    }
    snprintf(journal,sizeof journal,"%s-journal",path);
    /* sqlite3_close refuses a busy handle. Never replace a file in use. */
    if (sqlite3_close(*live)) {
        if (guard>=0) close(guard);
        return DB_ERROR;
    }
    *live=NULL;
    if (!rc && (!absent(journal) || rename(NEXT "/ledger.db",path) ||
                !sync_dir(".") || !sync_dir(NEXT))) rc=DB_ERROR;
    if (!backups_settle()) rc=DB_ERROR;
    if (guard>=0) close(guard);
    return rc;
}
