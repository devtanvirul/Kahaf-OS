#ifndef KAHAF_LIVE_STATE_H
#define KAHAF_LIVE_STATE_H
#include <stdbool.h>
#include <stdint.h>

/* Current speeds. The collector writes one sample at a time to the private
 * runtime directory in RAM while somebody watches. Nothing here reaches the
 * flash, and nothing here is used for accounting. */
enum { LIVE_MAX=1024, LIVE_LEAST=1, LIVE_MOST=300 };
/* The first reading of a counter has nothing to compare with. */
#define LIVE_WAITING UINT64_MAX
typedef struct {
    unsigned char mac[6],unused[2];
    uint64_t owner;
    uint64_t up,down;      /* bytes since the reading before, or LIVE_WAITING */
} LiveRow;
typedef struct {
    int64_t stamp;         /* CLOCK_BOOTTIME milliseconds of the reading */
    uint32_t serial;       /* never zero, changes with every reading */
    uint32_t elapsed;      /* milliseconds since the reading before, or zero */
    uint32_t count;        /* registered devices that are counted */
    uint32_t settling;     /* a device was changed and is not in the rows yet */
    LiveRow rows[LIVE_MAX];
} LiveState;

bool live_write(const char *runtime,const LiveState *state);
/* False for a missing or unsafe file. The reader judges the age itself. */
bool live_read(const char *runtime,LiveState *out);
void live_clear(const char *runtime);

/* The panel asks for readings by renewing this file. Without a fresh one the
 * collector reads no live counters at all. Returns the seconds between
 * readings, or zero when nobody watches. */
bool live_want(const char *runtime,int interval);
int live_wanted(const char *runtime);
int64_t live_now(void);
#endif
