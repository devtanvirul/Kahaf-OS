#ifndef KAHAF_WATCH_H
#define KAHAF_WATCH_H
#include "../backend/admin.h"
#include "../native/status.h"
#include <stddef.h>

/* What the owner's phone may know without a session, so that the app can
 * notify: counts and nothing else. No name, number, phone, amount or MAC
 * address, and nothing here changes a record.
 *
 * Reply: status, day (4), customers that are expired, in grace, expired since
 * yesterday and in grace since yesterday (2 each), LinkState of the internet
 * line, 1 if the devices could be read, number of marks, customers that say they
 * paid (2), time of the newest of them (4), marks (4 each). A
 * mark stands for one device that nobody has registered. It is sealed with the
 * password verifier, so it says "the same device as before" and not which. */
enum { WATCH_KEY=80, WATCH_ASK=81, WATCH_MARKS=32, WATCH_MARK=4, WATCH_HEAD=22,
       WATCH_REPLY=WATCH_HEAD+WATCH_MARKS*WATCH_MARK };
size_t watch_reply(const char *interface,enum LinkState line,const Verifier *verifier,sqlite3 *db,
                   unsigned char *out,int64_t wall,int today,int yesterday);
#endif
