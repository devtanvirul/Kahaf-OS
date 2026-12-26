#ifndef KAHAF_PEEK_H
#define KAHAF_PEEK_H
#include "meter.h"

/* Reads the counters of our table straight from the kernel, without starting
 * nft. Changes nothing. False unless every counter of the table was found
 * exactly once. The checks that the table is still ours stay with METER_READ. */
bool meter_peek(const MeterTable *table,Reading *rows);
#endif
