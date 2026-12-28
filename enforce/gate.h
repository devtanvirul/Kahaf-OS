#ifndef KAHAF_GATE_H
#define KAHAF_GATE_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "../traffic/nft.h"

/* The only thing the privileged process accepts: devices that may use the
 * internet. The devices of one group, a customer, share one download and one
 * upload limit in Mbit/s. Zero means unlimited. */
enum { GATE_MAX=2048, GATE_RATE=9999, OPEN_MAX=128 };
typedef struct {
    uint64_t key,group;
    uint16_t down,up;
    unsigned char mac[6],zero[3];
    unsigned char grace;    /* 1: gets the reminder when it joins the Wi-Fi, see gate.c */
    unsigned char priority; /* Normal, High, Low as in policy/rates.h */
    unsigned char late;     /* 1: the plan has ended, only the open addresses. After all others. */
} Pass;

/* What the portal writes into the DSCP field of an answer. The rules take it out
 * again and act on it for the device that gets the answer. Nobody else can
 * send a packet from the router's own address and port to that device. */
enum GateSign { SIGN_CLOSE=1, SIGN_HOLD, SIGN_WAVE };

/* Systems send with a time to live of 64, 128 or 255 and every router on the way
 * takes one off. Anything else came through the router of a customer. */
#define GATE_DIRECT "{ 64, 128, 255 }"
static inline bool gate_behind(unsigned ttl) { return ttl!=64 && ttl!=128 && ttl!=255; }

/* LOST: the table or the interface is not the one we created. */
enum GateResult { GATE_OK, GATE_LOST, GATE_FAILED };
enum GateOp { GATE_SET=1, GATE_CHECK, GATE_ENDED };
typedef struct { uint32_t op,count; Pass rows[GATE_MAX]; } GateRequest;
/* What the rows marked late may reach, public IPv4 addresses, and how fast each
 * of their devices is in kbit/s. No speed closes all of it. */
typedef struct { uint32_t op,count,pace; unsigned char to[OPEN_MAX][4]; } OpenRequest;
typedef struct { uint32_t result,offload,share,unused; } GateReply;

typedef struct {
    char device[16];
    unsigned index;
    bool valid,offload;
    unsigned char portal[4]; /* Where web requests of blocked devices go. */
    unsigned port;           /* Zero leaves them blocked like the rest. */
    int64_t listed; /* last full comparison, seconds */
    size_t count;
    Pass rows[GATE_MAX];
    unsigned pace;
    size_t opens;
    unsigned char open[OPEN_MAX][4];
    Addresses self;
    uint64_t signature;
} Gate;

/* Text generation and parsing, separate from the process handling. */
bool gate_valid(const GateRequest *request,size_t bytes);
bool gate_open_valid(const OpenRequest *request,size_t bytes);
/* The rows that may use the internet. They come first. */
size_t gate_passing(const Gate *gate);
size_t gate_create(const Gate *next,char *out,size_t size);
bool gate_parse(char *listing,const Gate *gate,uint64_t *signature);
/* The notice page is offered only while the router owns its address. */
bool gate_portal(const Gate *gate);
bool gate_foreign(const char *listing,const char *device);

/* Keeps a table left by a crash, unless it guards another interface. */
void gate_adopt(const Gate *gate);
void gate_request(Gate *gate,const GateRequest *request,GateReply *reply);
void gate_open(Gate *gate,const OpenRequest *request,GateReply *reply);
bool gate_remove(void);
#endif
