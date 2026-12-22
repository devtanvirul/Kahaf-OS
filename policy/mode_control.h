#ifndef KAHAF_MODE_CONTROL_H
#define KAHAF_MODE_CONTROL_H
#include "../backend/admin.h"

enum PolicyMode { MODE_KAHAF, MODE_OPENWRT };
typedef struct { sqlite3_int64 revision; enum PolicyMode mode; } ModeState;
/* Single service under state_lock. A guard must survive worker death.
 * install rebuilds from fresh evidence and verifies both directions.
 * A failed release MUST leave the guard in place. */
typedef struct {
    void *ctx;
    bool (*hold)(void *);
    bool (*install)(void *,enum PolicyMode);
    bool (*release)(void *);
} ModeDriver;
enum { MODE_ROLLED_BACK=-20, MODE_RECOVERY_REQUIRED=-21 };

int mode_open(bool initialize,sqlite3 **out);
int mode_recover(sqlite3 *db,const ModeDriver *driver);
int mode_read(sqlite3 *db,Admin *admin,const Ticket *ticket,int64_t now,ModeState *out);
int mode_change(sqlite3 *db,Admin *admin,const Ticket *ticket,int64_t now,
                sqlite3_int64 expected,enum PolicyMode target,const ModeDriver *driver);
#endif
