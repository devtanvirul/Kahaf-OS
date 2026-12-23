#ifndef KAHAF_TRAFFIC_HOURS_H
#define KAHAF_TRAFFIC_HOURS_H
#include "meter.h"
#include <sqlite3.h>

/* Usage by the time of day, collected in memory and saved every half hour and
 * at the end of each two-hour part, to spare the flash. A crash loses at most
 * that detail. usage.db has every total. */
typedef struct {
    int64_t end;                      /* UTC second at which this part ends */
    bool unsaved;
    int64_t since;                    /* boot-time second of the first unsaved batch */
    size_t count;
    struct { sqlite3_int64 customer; uint64_t up,down; } rows[METER_MAX];
} Hours;

/* Chooses the part in which a batch began. Call before hours_add. */
void hours_batch(Hours *h,int64_t began,int64_t boot);
void hours_add(Hours *h,sqlite3_int64 customer,uint64_t up,uint64_t down);
/* Saves when it is time, or always. False: kept in memory for the next try. */
bool hours_save(Hours *h,int64_t boot,bool now);
/* UTC second at which the part of the day ends that holds this one. */
int64_t hours_end(int64_t utc);
#endif
