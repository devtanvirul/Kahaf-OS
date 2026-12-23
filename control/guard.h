#ifndef KAHAF_GUARD_H
#define KAHAF_GUARD_H
#include <stdbool.h>

/* One file or several, changed and taken back together. */
enum { GUARD_FIREWALL=1, GUARD_NETWORK=2, GUARD_DHCP=4, GUARD_WIRELESS=8, GUARD_FILES=4 };
/* A change that nobody confirmed goes back: at start, at stop and in time. */
bool guard_start(void);
void guard_stop(void);
void guard_tick(void);
/* Milliseconds until guard_tick has work, or -1. */
int guard_wait(void);
/* The files that wait for an answer or 0, and the seconds that are left. */
int guard_pending(int *seconds);
bool guard_keep(void);
bool guard_undo(void);
/* Recognizes a changed file. It protects against accidents, not attacks. */
bool guard_revision(int which,unsigned char out[8]);
/* A change waits for its answer, or somebody has unsaved edits. */
bool guard_busy(int which);
/* Saves the old files, runs the uci batch, checks the result and reloads the
 * services. When a step fails, the old files are already back. */
bool guard_change(int which,const char *script,bool (*check)(const void *),const void *wanted);
#endif
