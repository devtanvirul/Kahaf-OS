#ifndef KAHAF_USAGE_H
#define KAHAF_USAGE_H
#include <stdint.h>

/* Devices in one batch. The collector counts no more than these. */
enum { USAGE_BATCH=1024 };

/* One stream per stable customer. The collector must issue a greater epoch
 * when the counters are recreated. Units are forwarded network-layer bytes. */
typedef struct { uint64_t customer,epoch,sequence,up,down; } UsageSample;
typedef struct { UsageSample last; uint64_t uploaded,downloaded; } Usage;
enum UsageResult { USAGE_OK, USAGE_REPEAT, USAGE_INVALID, USAGE_OVERFLOW };
enum UsageResult usage_record(Usage *state,UsageSample next);
#endif
