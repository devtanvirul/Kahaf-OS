#ifndef KAHAF_MONITOR_H
#define KAHAF_MONITOR_H
#include "leases.h"

/* Serialized calls from a trusted launcher. Each producer gets a fresh
 * generation and an empty lease file. Notifications only trigger rereads. */
typedef struct {
    LeaseTable table;
    uint64_t generation;
    uint64_t retired;
    uint32_t producer;
} LeaseMonitor;

enum LeaseResult monitor_read(LeaseMonitor *m, FILE *snapshot, uint32_t gateway,
                              uint64_t generation, uint32_t producer, bool alive,
                              uint64_t now, bool synced);
#endif
