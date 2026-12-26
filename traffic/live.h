#ifndef KAHAF_LIVE_H
#define KAHAF_LIVE_H
#include "recorder.h"
#include "../policy/live_state.h"

/* Live speeds between two readings of the same counters. It only looks at the
 * recorder: the stored history, its timing and its checks stay as they are. */
typedef struct {
    LiveState state;
    Reading before[METER_MAX],now[METER_MAX];
    size_t count;          /* of before */
    int64_t taken;         /* milliseconds of before, zero if none */
    int64_t due,looked;
    int interval;
    bool shown;
} Live;

/* Takes a reading when one is wanted and due. Returns the milliseconds until
 * it wants to be called again. */
int live_step(Live *l,const Recorder *r,const char *runtime,
              enum MeterResult (*peek)(void *,Reading *,size_t *),void *context);
#endif
