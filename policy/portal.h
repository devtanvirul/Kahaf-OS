#ifndef KAHAF_PORTAL_H
#define KAHAF_PORTAL_H
#include "../backend/registry.h"
#include <stdio.h>
#include "leases.h"

/* Resolve this binding on the trusted customer interface. Never take a
 * device ID, MAC, account or calendar date from a browser request. */
typedef struct {
    sqlite3_int64 owner,device;
    char mac[13];
} Station;

typedef struct {
    const char *brand,*support,*contact;
    const char *grace_title,*grace_message,*expired_title,*expired_message;
    bool show_phone;
    const char *start_title,*start_message; /* For a device that is not registered. */
} PortalPrefs;

typedef struct {
    enum Access access;
    Station station;
    bool pending;
    int due,end;
    sqlite3_int64 version,settings_revision;
    uint64_t revision;
    int64_t fee,credit;
    char name[129],phone[33];
} Notice;

int portal_resolve(sqlite3 *db,LeaseTable *leases,uint64_t now,uint32_t peer,
                   const uint8_t mac[6],Station *out);
int portal_init(sqlite3 *db);
int portal_read(sqlite3 *db,const Station *station,int today,Notice *out);
int portal_ack(sqlite3 *db,const Station *station,int today,const Notice *displayed);
int portal_render(FILE *out,const Notice *notice,const PortalPrefs *prefs);
/* Adds the acknowledgment form. The token is 32 lowercase hex digits. */
int portal_render_ack(FILE *out,const Notice *notice,const PortalPrefs *prefs,const char *token);
/* Without internet and without a bill: not registered yet, or blocked. The
 * address is the one the router sees for this very device, or NULL. */
int portal_render_off(FILE *out,const PortalPrefs *prefs,bool blocked,const uint8_t mac[6]);
#endif
