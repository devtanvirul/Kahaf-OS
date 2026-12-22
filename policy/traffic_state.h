#ifndef KAHAF_TRAFFIC_STATE_H
#define KAHAF_TRAFFIC_STATE_H
#include <stdbool.h>
#include <stdint.h>

/* What the collector is doing, for the panel. Kept in the private runtime
 * directory in RAM, never on flash. Contains no customer data. */
enum TrafficMode {
    TRAFFIC_OFF, TRAFFIC_RECORDING, TRAFFIC_CLOCK, TRAFFIC_OFFLOAD,
    TRAFFIC_COUNTERS, TRAFFIC_STORAGE, TRAFFIC_EMPTY
};
typedef struct {
    int64_t beat;    /* CLOCK_BOOTTIME seconds, so a clock change cannot fake it */
    int64_t stamp;   /* UTC second of the last saved reading, zero if none */
    uint32_t mode, recording, mismatched, excess;
} TrafficState;
enum { TRAFFIC_STALE=90 };

bool traffic_state_write(const char *runtime,const TrafficState *state);
/* A missing, stale or unsafe file reads as TRAFFIC_OFF. */
void traffic_state_read(const char *runtime,TrafficState *out);
void traffic_state_clear(const char *runtime);
#endif
