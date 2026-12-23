#ifndef KAHAF_RECORDER_H
#define KAHAF_RECORDER_H
#include <sys/stat.h>
#include "meter.h"
#include "hours.h"
#include "../policy/scheduler.h"
#include "../policy/traffic_state.h"

_Static_assert((int)METER_MAX==(int)USAGE_BATCH,"every counted device fits into one batch");
typedef struct {
    void *context;
    enum MeterResult (*set)(void *,bool reset,const Station *,size_t);
    /* Fills at most METER_MAX readings for the stations set last. */
    enum MeterResult (*read)(void *,Reading *,size_t *);
    /* UTC and boot-time seconds, and whether the clock is synchronized. */
    bool (*clock)(void *,int64_t *wall,int64_t *boot,bool *synced);
} Probe;

typedef struct {
    sqlite3_int64 device,owner,binding;
    char mac[13];
    uint64_t key,epoch,sequence,up,down;
} Stream;

typedef struct {
    Probe probe;
    sqlite3 *registry,*ledger;
    struct stat registry_file,ledger_file;
    sqlite3_int64 version,last;       /* last: newest stored reading, UTC */
    Stream streams[METER_MAX],next[METER_MAX];
    size_t count,planned;
    Snapshot batch;
    bool counting;                    /* our counters are valid for streams */
    bool changed,later,held;          /* held: batch waits for a busy store */
    uint64_t bound;                   /* digest of the current bindings */
    uint64_t key;
    int64_t offset;                   /* wall minus boot of a trusted clock */
    bool trusted;
    int64_t retry,checked,edited,rebuilt; /* boot-time seconds */
    int months;                       /* full months of history to keep, 0: all */
    int64_t tidied;                   /* boot-time second of the next look */
    Hours hours;
    bool hourless;                    /* said that they cannot be saved */
    char said[160];
    TrafficState state;
} Recorder;

/* The current directory is the private state directory. One step never
 * blocks longer than the probe and the bounded database waits. Returns the
 * UTC second at which the next step matters most, or zero for no deadline. */
int64_t recorder_step(Recorder *r);
/* Final reading on a clean stop. Closes both stores. */
void recorder_stop(Recorder *r);
#endif
