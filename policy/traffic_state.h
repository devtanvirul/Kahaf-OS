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

/* The same for access enforcement. SILENT is what a reader gets when the
 * service left without a clean stop, so its last rules may still be there. */
enum AccessMode {
    ACCESS_OFF, ACCESS_ACTIVE, ACCESS_CLOCK, ACCESS_OFFLOAD,
    ACCESS_STORAGE, ACCESS_RULES, ACCESS_SILENT
};
typedef struct {
    int64_t beat;
    uint32_t mode,installed;  /* installed: rules are in place and verified */
    uint32_t allowed,denied;  /* registered devices */
    uint32_t day,share;       /* date of the decision, YYYYMMDD, and ShareState */
} AccessState;
enum { ACCESS_BEAT=5, ACCESS_STALE=15 };
bool access_state_write(const char *runtime,const AccessState *state);
void access_state_read(const char *runtime,AccessState *out);
void access_state_clear(const char *runtime);
#endif
