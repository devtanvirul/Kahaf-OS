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
#define PART "import-part"
#define INCOMING "import-new"
#define TODAY "daily-new"
static const char *names[]={"","backup-1","backup-2","backup-3",UNDO,"imported","daily-1","daily-2"};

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

/* TODAY is complete once it is visible, as with FRESH. */
static bool shelve(void)
{
    if (absent(TODAY)) return true;
    if (!absent(names[BACKUP_DAILY]) && (!discard(names[BACKUP_DAILY+1]) || !move(names[BACKUP_DAILY],names[BACKUP_DAILY+1]))) return false;
    return move(TODAY,names[BACKUP_DAILY]);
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

/* INCOMING passed every check before it became visible. PART never did. */
static bool receive(void)
{
    if (!discard(PART)) return false;
    return absent(INCOMING) || (discard(names[BACKUP_IMPORT]) && move(INCOMING,names[BACKUP_IMPORT]));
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
    /* A deletion that was cut off leaves an empty slot. Others are not empty. */
    for (int i=1;i<=BACKUP_COUNT;i++) {
        char path[64];
        snprintf(path,sizeof path,"%s/ledger.db",names[i]);
        if (!absent(names[i]) && absent(path)) (void)rmdir(names[i]);
    }
    return discard(NEXT) && receive() && rotate() && shelve() && sweep();
}

bool backup_path(int slot,char out[64])
{
    if (slot<1 || slot>BACKUP_COUNT) return false;
    struct stat dir,file;
    snprintf(out,64,"%s/ledger.db",names[slot]);
    return !lstat(names[slot],&dir) && S_ISDIR(dir.st_mode) && dir.st_uid==geteuid() &&
        !(dir.st_mode&0077) && !lstat(out,&file) && S_ISREG(file.st_mode) &&
        file.st_uid==geteuid() && !(file.st_mode&0077) && file.st_nlink==1;
}

void backups_list(BackupInfo out[BACKUP_COUNT])
{
    memset(out,0,BACKUP_COUNT*sizeof *out);
    for (int i=1;i<=BACKUP_COUNT;i++) {
        char path[64];
        struct stat st;
        if (backup_path(i,path) && !lstat(path,&st) && st.st_mtime>0) {
            out[i-1].saved=st.st_mtime;
            out[i-1].bytes=st.st_size;
        }
    }
}

/* Leave room for the live journal. This is a check, not a reservation. */
static bool space(uint64_t bytes,unsigned copies)
{
    struct statvfs fs;
    if (statvfs(".",&fs)) return false;
    uint64_t need=(bytes+65536)*(copies+1);
    return fs.f_frsize && (uint64_t)fs.f_bavail>need/fs.f_frsize;
}

static bool room(const char *path,unsigned copies)
{
    struct stat st;
    return !lstat(path,&st) && space((uint64_t)st.st_size,copies);
}

int backup_create(sqlite3 *live,const char *path)
{
    if (!backups_settle() || !room(path,1)) return DB_ERROR;
    int rc=ledger_snapshot(live,FRESH);
    if (rc) return rc;
    return rotate() ? OK : DB_ERROR;
}

int backup_daily(sqlite3 *live,const char *path)
{
    if (!backups_settle() || !room(path,1)) return DB_ERROR;
    int rc=ledger_snapshot(live,TODAY);
    if (rc) return rc;
    return shelve() ? OK : DB_ERROR;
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

int backup_delete(int slot,int64_t saved)
{
    char path[64];
    struct stat st;
    if (!backups_settle()) return DB_ERROR;
    if (!backup_path(slot,path) || lstat(path,&st) || st.st_mtime!=saved) return BAD_INPUT;
    return discard(names[slot]) ? OK : DB_ERROR;
}

int backup_check(int slot)
{
    char path[64];
    return backup_path(slot,path) ? ledger_check(names[slot]) : BAD_INPUT;
}

int backup_usable(sqlite3 *live,int slot)
{
    char path[64];
    return live && backup_path(slot,path) ? ledger_usable(live,names[slot]) : BAD_INPUT;
}

bool backups_full(void)
{
    for (int i=1;i<=BACKUP_SLOTS;i++) if (absent(names[i])) return false;
    return true;
}

int backup_stage(uint64_t bytes,bool replace,int *fd)
{
    if (!backups_settle()) return DB_ERROR;
    if (!replace && !absent(names[BACKUP_IMPORT])) return BAD_INPUT;
    if (!space(bytes,2) || mkdir(PART,0700)) return DB_ERROR;
    *fd=open(PART "/ledger.db",O_RDWR|O_CREAT|O_EXCL|O_NOFOLLOW|O_CLOEXEC,0600);
    if (*fd>=0) return OK;
    backup_unstage();
    return DB_ERROR;
}

void backup_unstage(void)
{
    (void)discard(PART);
}

int backup_accept(sqlite3 *reference,int64_t saved)
{
    /* A rollback-journal database only. SQLite would create extra files
     * beside a file that claims write-ahead logging. */
    unsigned char head[20];
    int fd=open(PART "/ledger.db",O_RDONLY|O_NOFOLLOW|O_CLOEXEC);
    if (fd<0) return DB_ERROR;
    ssize_t n=read(fd,head,sizeof head);
    close(fd);
    if (n!=(ssize_t)sizeof head || memcmp(head,"SQLite format 3",16) ||
        head[18]!=1 || head[19]!=1) return BAD_INPUT;
    if (ledger_recover(reference,PART,INCOMING)) return BAD_INPUT;
    const struct timespec times[2]={{.tv_nsec=UTIME_OMIT},{.tv_sec=saved}};
    if (utimensat(AT_FDCWD,INCOMING "/ledger.db",times,AT_SYMLINK_NOFOLLOW)) return DB_ERROR;
    return receive() ? OK : DB_ERROR;
}
