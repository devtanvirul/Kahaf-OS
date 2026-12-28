#ifndef KAHAF_DECIDE_H
#define KAHAF_DECIDE_H
#include <sqlite3.h>
#include <sys/stat.h>
#include "gate.h"
#include "../policy/traffic_state.h"

typedef struct {
    void *context;
    enum GateResult (*set)(void *,const Pass *,size_t,bool *offload,uint32_t *share);
    enum GateResult (*check)(void *,bool *offload,uint32_t *share);
    bool (*clock)(void *,int64_t *wall,int64_t *boot,bool *synced);
} GateProbe;

typedef struct {
    GateProbe probe;
    sqlite3 *registry;
    struct stat file;
    sqlite3_int64 version;
    int latest,day;           /* newest recorded date, date of the last decision */
    int clock;
    int64_t good;             /* boot-time second of the last successful read */
    bool known,pending,excess; /* known: rows hold a complete decision */
    Pass rows[GATE_MAX],next[GATE_MAX],ended[GATE_MAX];
    size_t count;
    bool keep,kept;           /* something stays open after a plan has ended */
    size_t late;              /* devices for which it does */
    char said[160];
    AccessState state;
} Decider;

/* The current directory is the private state directory. */
void decide_step(Decider *d);
void decide_stop(Decider *d);
#endif
