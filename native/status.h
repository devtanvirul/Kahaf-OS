#ifndef KAHAF_STATUS_H
#define KAHAF_STATUS_H
#include "../backend/admin.h"
#include <stddef.h>

/* Read-only router and account totals. No path, name or command comes from a
 * request. Interface names come from the service command line, set by init. */
enum { STATUS_SYSTEM=42, STATUS_LINKS=43, STATUS_CUSTOMERS=44 };
enum { STATUS_ROLES=3, STATUS_NAME=16, STATUS_ROW=STATUS_NAME+17 };
enum { STATUS_PORTS=8, STATUS_PORT=STATUS_NAME+6 };
enum { STATUS_LINKS_REPLY=1+STATUS_ROLES*STATUS_ROW+STATUS_PORTS*STATUS_PORT };
enum { STATUS_FIELDS=11, STATUS_MODEL=64, STATUS_RELEASE=48, STATUS_COUNTS=7 };
enum LinkState { LINK_UNSET, LINK_UNKNOWN, LINK_UP, LINK_DOWN, LINK_MISSING };
/* A socket of the router. Off: switched off in the settings, or unreadable. */
enum PortState { PORT_NONE, PORT_OFF, PORT_EMPTY, PORT_UP };
typedef struct {
    char name[STATUS_NAME];
    bool set; /* A rejected name keeps this flag with an empty name. */
} StatusLink;
typedef struct { StatusLink role[STATUS_ROLES]; } StatusLinks;

/* Three arguments: management, customer and WAN devices. A dash is unset.
 * An unusable name never stops the service. It is reported as unavailable. */
void status_links(StatusLinks *links, char **names);

/* The WAN device from the arguments. Without one, the device of the default
 * IPv4 route: the lowest metric, never the own, the customer or a ZeroTier
 * network. It stays the last one found while there is no route, so that a
 * pulled cable shows as down. Empty if none was ever found. One thread only. */
const char *status_wan(const StatusLinks *links);

/* Numbers are 8 bytes. All bits set means unavailable. Text is zero padded
 * and empty when unavailable. Replies: 201, 276 and 57 bytes, or 1 on refusal.
 * The links end with one row for each Ethernet socket, sorted by name, the rest
 * zero: name (16), PortState, speed in Mbit/s (4, zero if unknown) and 1 for
 * full duplex, 2 for half, 0 if unknown. */
size_t status_request(const StatusLinks *links, Admin *admin, sqlite3 *db,
                      const unsigned char *in, size_t n, unsigned char *out,
                      int64_t now, int day);

/* The state of that device. LINK_UNSET if there is none. */
enum LinkState status_line(const StatusLinks *links);

/* Bytes received and sent by one interface. False if either is unreadable. */
bool status_counters(const char *name, uint64_t *rx, uint64_t *tx);
#endif
