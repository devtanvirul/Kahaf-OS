#ifndef KAHAF_DRIVE_STATE_H
#define KAHAF_DRIVE_STATE_H
#include <stdbool.h>
#include <stdint.h>

/* How the copies for Google Drive are doing, for the panel. Only drive/ writes
 * this file, as root, in a folder that only root can change. No address, key or
 * passphrase is in it. */
#ifndef DRIVE_STATE_FILE
#define DRIVE_STATE_FILE "/var/run/kahaf-drive/state"
#endif
/* Request DRIVE_READ: version, operation, ticket (64), 1. Reply: zero, 1 if it is
 * set up, 1 while a copy is made, 1 if the last try failed, then the times of
 * the last try and the last copy that arrived, and its size (8 each). */
enum { DRIVE_READ=111, DRIVE_REPLY=28 };
typedef struct { int on,busy,trouble; int64_t tried,last,size; } DriveState;
bool drive_state_read(DriveState *out);
#endif
