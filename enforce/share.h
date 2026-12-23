#ifndef KAHAF_SHARE_H
#define KAHAF_SHARE_H
#include "gate.h"

/* Fair use of the internet line. The customers together get one speed per
 * direction in Mbit/s, zero for no queue. See share.c. */
typedef struct { uint64_t group; unsigned char priority; } Lane;
typedef struct {
    char device[16],line[16]; /* customers, internet */
    unsigned down,up;
    unsigned index,far;       /* interface numbers when it was installed */
    bool valid;
    uint32_t state;
    int64_t next;             /* second of the next full comparison or attempt */
    uint64_t signature;
} Share;

/* Also the values in the state file for the panel. */
enum ShareState { SHARE_OFF, SHARE_ON, SHARE_FAILED, SHARE_FOREIGN, SHARE_NO_LINE, SHARE_STATES };

/* Text generation and parsing, separate from the process handling. */
size_t share_lanes(const Pass *rows,size_t count,Lane lanes[GATE_MAX]);
size_t share_rules(const Share *s,const Pass *rows,size_t count,const Lane *lanes,size_t used,char *out,size_t size);
size_t share_queue(const char *device,unsigned speed,const Lane *lanes,size_t used,char *out,size_t size);
size_t share_leaves(const char *device,size_t used,char *out,size_t size);
/* Handle of the root queue in the output of tc: 0 for the kernel's own, 1 for
 * ours, -1 for one of somebody else. */
int share_root(const char *listing);
/* The interface of the IPv4 default route with the lowest metric. */
bool share_line(const char *routes,char out[16]);

/* Runs after the access rules are in place and never changes them. Any
 * failure removes the queues, so that traffic flows as without this file. */
uint32_t share_step(Share *s,const Pass *rows,size_t count,bool changed);
void share_remove(void);
#endif
