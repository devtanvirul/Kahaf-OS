#ifndef KAHAF_LEASES_H
#define KAHAF_LEASES_H
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#define LEASE_LIMIT 128
typedef struct {
    uint64_t expires;
    uint32_t address; /* host byte order */
    uint8_t mac[6];
    bool conflict;
} Lease;
typedef struct {
    uint64_t revision, clock;
    size_t count;
    Lease items[LEASE_LIMIT];
} LeaseTable;

enum LeaseResult { LEASE_OK, LEASE_STALE, LEASE_INVALID };
/* One trusted, serialized producer per IPv4 /24. New invalid input revokes
 * existing bindings. A replay cannot replace a newer complete snapshot. */
enum LeaseResult lease_update(LeaseTable *table, FILE *source, uint32_t gateway,
                              uint64_t revision, uint64_t now);
const Lease *lease_lookup(const LeaseTable *table, const uint8_t mac[6], uint64_t now);
#endif
