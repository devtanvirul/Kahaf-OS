#ifndef KAHAF_ADDRESSES_H
#define KAHAF_ADDRESSES_H
#include <stdbool.h>
#include <stdint.h>
#include <time.h>

/* Seconds. A list with other devices is saved after the pause, an equal one
 * with its later end times after the age. */
enum { ADDRESSES_PAUSE=300, ADDRESSES_AGE=10800 };
#define ADDRESSES_NAME "addresses"
typedef struct {
    int64_t at;            /* boot-time second of the last try, 0 before the first */
    uint64_t devices;      /* who has which address in the saved list */
    struct timespec seen;  /* time of the lease file that was saved */
} Addressbook;

/* Copies the IPv4 leases of dnsmasq to the state directory when it is time.
 * Call it often. "last" is for a clean stop and does not wait for the pause. */
void addresses_keep(Addressbook *book,const char *leases,const char *state,int64_t now,bool last);
#endif
