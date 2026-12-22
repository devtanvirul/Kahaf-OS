#ifndef KAHAF_GUARD_H
#define KAHAF_GUARD_H
/* A restore renames a new file over billing.db. A journal written by another
 * process at that moment would belong to the old file and could be replayed
 * into the new one. The restore and every outside write hold this lock.
 * Call from the private state directory. Close the descriptor to release.
 * Returns -1 if the lock is not free within the limit. */
int store_guard(int milliseconds);
#endif
