#ifndef KAHAF_METER_H
#define KAHAF_METER_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* The only thing the privileged process accepts: a number and six bytes. */
enum { METER_MAX=256 };
typedef struct { uint64_t key; unsigned char mac[6]; unsigned char zero[2]; } Station;
typedef struct { uint64_t key,up,down; } Reading; /* network-layer bytes */

/* LOST: the table, a counter or the interface is not the one we created. */
enum MeterResult { METER_OK, METER_LOST, METER_OFFLOAD, METER_FAILED };
enum MeterOp { METER_RESET=1, METER_SET, METER_READ };
typedef struct { uint32_t op,count; Station rows[METER_MAX]; } MeterRequest;
typedef struct { uint32_t result,count; Reading rows[METER_MAX]; } MeterReply;

/* Router addresses. Traffic to and from them is not forwarded traffic. */
enum { METER_ADDRESSES=128 };
typedef struct { size_t v4,v6; unsigned char a4[METER_ADDRESSES][4],a6[METER_ADDRESSES][16]; } Addresses;

typedef struct {
    char device[16];
    unsigned index;
    bool valid;
    size_t count;
    Station rows[METER_MAX];
    Addresses self;
    uint64_t signature;
} MeterTable;

/* Text generation and parsing, separate from the process handling. */
bool meter_valid(const MeterRequest *request,size_t bytes);
size_t meter_create(const MeterTable *next,char *out,size_t size);
size_t meter_change(const MeterTable *old,const MeterTable *next,char *out,size_t size);
bool meter_parse(char *listing,const MeterTable *table,Reading *rows,uint64_t *signature);
bool meter_offload(char *listing);

/* The interface must exist, be Ethernet and not be a bridge port. */
bool meter_interface(const char *name);
void meter_request(MeterTable *table,const MeterRequest *request,MeterReply *reply);
bool meter_remove(void);
#endif
