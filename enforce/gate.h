#ifndef KAHAF_GATE_H
#define KAHAF_GATE_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "../traffic/nft.h"

/* The only thing the privileged process accepts: devices that may use the
 * internet, each a number and six bytes. Speed limits can later give a pass
 * a class number in place of the zero bytes. */
enum { GATE_MAX=2048 };
typedef struct { uint64_t key; unsigned char mac[6]; unsigned char zero[2]; } Pass;

/* LOST: the table or the interface is not the one we created. */
enum GateResult { GATE_OK, GATE_LOST, GATE_FAILED };
enum GateOp { GATE_SET=1, GATE_CHECK };
typedef struct { uint32_t op,count; Pass rows[GATE_MAX]; } GateRequest;
typedef struct { uint32_t result,offload; } GateReply;

typedef struct {
    char device[16];
    unsigned index;
    bool valid,offload;
    int64_t listed; /* last full comparison, seconds */
    size_t count;
    Pass rows[GATE_MAX];
    Addresses self;
    uint64_t signature;
} Gate;

/* Text generation and parsing, separate from the process handling. */
bool gate_valid(const GateRequest *request,size_t bytes);
size_t gate_create(const Gate *next,char *out,size_t size);
bool gate_parse(char *listing,const Gate *gate,uint64_t *signature);
bool gate_foreign(const char *listing,const char *device);

/* Keeps a table left by a crash, unless it guards another interface. */
void gate_adopt(const Gate *gate);
void gate_request(Gate *gate,const GateRequest *request,GateReply *reply);
bool gate_remove(void);
#endif
