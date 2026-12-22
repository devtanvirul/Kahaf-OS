#ifndef KAHAF_BACKUPS_H
#define KAHAF_BACKUPS_H
#include "../backend/storage.h"

/* Fixed private directories next to the live store. Slots 1 to 3 hold the
 * newest backups in order. Slot 4 holds the records replaced by a restore. */
enum { BACKUP_SLOTS=3, BACKUP_UNDO=4 };
typedef struct { int64_t saved,bytes; } BackupInfo;

/* Working directory is the state directory, under state_lock, one writer. */
/* Finish or drop interrupted work. Call before the first use. */
bool backups_settle(void);
bool backup_path(int slot,char out[64]);
void backups_list(BackupInfo out[BACKUP_UNDO]);
int backup_create(sqlite3 *live,const char *path);
/* Takes ownership of *live and always closes it. The caller must reopen the
 * store after any result. OK means the slot is now the live store. */
int backup_restore(sqlite3 **live,const char *path,int slot);
#endif
