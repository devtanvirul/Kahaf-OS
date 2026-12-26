#ifndef KAHAF_LIVE_VIEW_H
#define KAHAF_LIVE_VIEW_H
#include "../backend/admin.h"
#include "live_state.h"
#include <stddef.h>

/* 76 current speeds, 77 how the panel shows them. */
enum { LIVE=76, MONITOR=77, LIVE_REPLY=1611, MONITOR_REPLY=7, LIVE_HEAD=52 };
enum { MONITOR_ON=1, MONITOR_CUSTOMERS=2, MONITOR_DEVICES=4, MONITOR_MINI=8, MONITOR_ALL=15 };
typedef struct { int interval,history; unsigned flags; } Monitor; /* seconds */
/* Every rule of the settings page. A graph needs a few points, and the
 * browser keeps at most LIVE_POINTS of them. */
enum { LIVE_POINTS=1200, LIVE_FEW=5, HISTORY_LEAST=30, HISTORY_MOST=3600 };
bool monitor_valid(const Monitor *m);
/* MONITOR_NAME in the current, private state directory. It has nothing to do
 * with the records, so it is no part of a backup of them. A missing or damaged
 * file means the defaults. */
#define MONITOR_NAME "monitor.conf"
void monitor_read(Monitor *out);
bool monitor_save(const Monitor *m);

typedef struct {
    Monitor monitor;
    bool loaded;
    int64_t asked;             /* milliseconds of the last live.want */
    /* Bytes of the internet interface. One reading serves every open page. */
    char wan[16];
    uint64_t rx,tx,down,up;
    int64_t taken;
    uint32_t elapsed,serial;
    unsigned link;             /* enum LiveLink */
    LiveState devices;         /* what the following pages of a reply come from */
    bool ready;
} LiveView;
enum LiveLink { LIVE_UNSET, LIVE_FIRST, LIVE_READY, LIVE_UNREADABLE };

/* The request holds a reading number (4) and a position in it (2), zero and
 * zero for the newest. An automatic request: it never prolongs the session.
 * Reply, big-endian: status, flags, interval (2), history (2), TrafficMode,
 * settling, LiveLink, WAN reading number (4), age (4), elapsed (4), down (6),
 * up (6), device reading number (4), age (4), elapsed (4), counted devices (2),
 * next position (2, zero at the end) and rows until a zero byte. Times are
 * milliseconds. A row is 1 idle, 2 active or 3 first reading, the MAC and the
 * customer (4). An active one continues with bytes up (5) and down (5).
 * A device without a row is not counted, so its speed is unknown. */
size_t live_request(LiveView *v,const char *wan,const char *runtime,Admin *admin,
                    const unsigned char *in,size_t n,unsigned char *out,int64_t now);
/* The request holds 1 to read or 2 to save, interval (2), history (2) and
 * flags. Reply: status, interval, history, flags, 1 if this is the default. */
size_t monitor_request(LiveView *v,Admin *admin,const unsigned char *in,size_t n,
                       unsigned char *out,int64_t now);
#endif
