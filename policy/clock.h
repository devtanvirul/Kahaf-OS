#ifndef KAHAF_CLOCK_H
#define KAHAF_CLOCK_H
#include <sqlite3.h>
#include <stdbool.h>

enum ClockState { CLOCK_READY, CLOCK_UNSET, CLOCK_EARLY };

/* True once a time service has set this clock since boot. An outage later
 * does not take it back. Reads kernel state only and never changes it. */
bool clock_disciplined(void);
/* Zero when nothing is dated yet, -1 on a storage error. */
int clock_latest(sqlite3 *db);
enum ClockState clock_state(bool disciplined,int today,int latest);
#endif
