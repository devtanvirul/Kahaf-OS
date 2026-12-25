#ifndef KAHAF_FOREIGN_H
#define KAHAF_FOREIGN_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Devices on the customer network that act as if they were the router, found by
 * ports/main.c. Kept in the private runtime directory in RAM, never on flash. */
enum { FOREIGN_MAX=8, FOREIGN_PORT=15, FOREIGN_BEAT=5, FOREIGN_STALE=30, FOREIGN_KEEP=86400 };
enum ForeignMode { FOREIGN_OFF, FOREIGN_BLOCKED, FOREIGN_WATCHED, FOREIGN_FAILED };
/* An IPv4 address server, an IPv6 router, or a device with the router's own address. */
enum ForeignKind { FOREIGN_DHCP=1, FOREIGN_IPV6, FOREIGN_ADDRESS };
typedef struct {
    int64_t last;                 /* CLOCK_BOOTTIME second */
    unsigned char mac[6],kind,via; /* via as in enum NearbyVia */
    unsigned char address[4];     /* zeros for IPv6 */
    char port[FOREIGN_PORT+1];
    unsigned char unused[4];
} ForeignRow;
typedef struct {
    int64_t beat;
    uint32_t mode,count;
    ForeignRow rows[FOREIGN_MAX]; /* newest first */
} ForeignState;

bool foreign_write(const char *runtime,const ForeignState *state);
/* A missing, stale or unsafe file reads as FOREIGN_OFF without rows. */
void foreign_read(const char *runtime,ForeignState *out);
void foreign_clear(const char *runtime);
#endif
