#include "monitor.h"

enum LeaseResult monitor_read(LeaseMonitor *m, FILE *snapshot, uint32_t gateway,
                              uint64_t generation, uint32_t producer, bool alive,
                              uint64_t now, bool synced)
{
    if (!m) return LEASE_INVALID;
    /* This is the current authority record, never an event payload. If it
     * regresses, withdraw access until the current source is available. */
    m->table.count=0;
    if (!generation || generation<m->generation || generation<=m->retired)
        return LEASE_STALE;
    if (generation>m->generation) {
        m->generation=generation;
        m->producer=producer;
    }
    if (!alive || producer<2 || producer!=m->producer) {
        m->retired=generation;
        return LEASE_INVALID;
    }
    if (!synced || !now || m->table.revision==UINT64_MAX) return LEASE_INVALID;
    return lease_update(&m->table,snapshot,gateway,m->table.revision+1,now);
}
