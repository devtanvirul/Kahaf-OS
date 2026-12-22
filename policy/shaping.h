#ifndef KAHAF_SHAPING_H
#define KAHAF_SHAPING_H
#include "rates.h"
#include "leases.h"
#include "ownership6.h"
#include <stdio.h>

/* Test topology only. The caller supplies verified address ownership
 * in a fixed, disposable dual-stack customer prefix. No command execution. */
typedef struct {
    sqlite3_int64 owner,device;
    unsigned host;
    char mac[13];
} ShapingLease;

typedef struct {
    LeaseTable *v4;
    const Binding6 *v6;
    size_t count;
    unsigned interface;
    uint64_t now;
    unsigned pool_up,pool_down; /* Mbps for capped accounts, 0 for independent ceilings. */
} ShapingEvidence;

int shaping_neighbor_rules(sqlite3 *db,const ShapingLease *lease,const ShapingEvidence *e,FILE *out);
int shaping_batch(sqlite3 *db,const ShapingLease *leases,size_t count,
                  const ShapingEvidence *evidence,FILE *out,FILE *classifier);
int shaping_refresh(sqlite3 *db,const ShapingLease *candidates,size_t count,
                    const ShapingEvidence *evidence,FILE *out,FILE *classifier);
int shaping_timer_arm(int fd,const ShapingEvidence *e);
int shaping_timer_refresh(int fd,sqlite3 *db,const ShapingLease *candidates,size_t count,
                          ShapingEvidence *e,FILE *queues,FILE *rules);
int shaping_watch_next(int fd,uint64_t generation,sqlite3 *db,const ShapingLease *candidates,
                       size_t count,ShapingEvidence *e,FILE *queues,FILE *rules);
#endif
