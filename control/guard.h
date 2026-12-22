#ifndef KAHAF_GUARD_H
#define KAHAF_GUARD_H
#include <stdbool.h>

enum GuardFile { GUARD_WIRELESS, GUARD_DHCP, GUARD_NETWORK, GUARD_FILES };
/* A change that nobody confirmed goes back: at start, at stop and in time. */
bool guard_start(void);
void guard_stop(void);
void guard_tick(void);
/* Milliseconds until guard_tick has work, or -1. */
int guard_wait(void);
/* The file that waits for an answer or -1, and the seconds that are left. */
int guard_pending(int *seconds);
bool guard_keep(void);
bool guard_undo(void);
/* Recognizes a changed file. It protects against accidents, not attacks. */
bool guard_revision(enum GuardFile which,unsigned char out[8]);
/* A change waits for its answer, or somebody has unsaved edits. */
bool guard_busy(enum GuardFile which);
/* Saves the old file, runs the uci batch, checks the result and reloads the
 * service. When a step fails, the old file is already back. */
bool guard_change(enum GuardFile which,const char *script,bool (*check)(const void *),const void *wanted);
#endif
