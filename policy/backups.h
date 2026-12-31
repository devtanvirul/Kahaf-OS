#ifndef KAHAF_BACKUPS_H
#define KAHAF_BACKUPS_H
#include "../backend/storage.h"

/* Fixed private directories next to the live store. Slots 1 to 3 hold the
 * newest backups in order. Slot 4 holds the records replaced by a restore.
 * Slot 5 holds the last imported file. Slots 6 and 7 hold the copy that the
 * router makes by itself every day and the one before. Rotation of the first
 * three never touches the others. */
enum { BACKUP_SLOTS=3, BACKUP_UNDO=4, BACKUP_IMPORT=5, BACKUP_DAILY=6, BACKUP_COUNT=7 };
typedef struct { int64_t saved,bytes; } BackupInfo;

/* Working directory is the state directory, under state_lock, one writer. */
/* Finish or drop interrupted work. Call before the first use. */
bool backups_settle(void);
bool backup_path(int slot,char out[64]);
void backups_list(BackupInfo out[BACKUP_COUNT]);
/* Structure and content of one stored copy, whatever its table layout. */
int backup_check(int slot);
/* Also requires the live layout, so the copy could be restored now. */
int backup_usable(sqlite3 *live,int slot);
/* Removes one stored copy for good, whichever slot. The saving time must still
 * match, so a copy that moved into the slot meanwhile stays. */
int backup_delete(int slot,int64_t saved);
/* The next backup removes the oldest one. */
bool backups_full(void);
int backup_create(sqlite3 *live,const char *path);
/* The same into slot 6. What was there moves to slot 7. */
int backup_daily(sqlite3 *live,const char *path);
/* Takes ownership of *live and always closes it. The caller must reopen the
 * store after any result. OK means the slot is now the live store. */
int backup_restore(sqlite3 **live,const char *path,int slot);

/* Import staging. An existing slot 5 is refused unless replace is set, and is
 * then kept until the new copy passed every check. */
int backup_stage(uint64_t bytes,bool replace,int *fd);
/* Checks the staged file like any backup and publishes it as slot 5.
 * BAD_INPUT means it is not a usable copy for this version. */
int backup_accept(sqlite3 *reference,int64_t saved);
void backup_unstage(void);
#endif
