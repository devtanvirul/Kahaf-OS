#ifndef KAHAF_PORTAL_SETTINGS_H
#define KAHAF_PORTAL_SETTINGS_H
#include "portal.h"

/* Seven UTF-8 fields in PortalPrefs order separated by ASCII US, then
 * a final US and '0' or '1'. Own texts for unregistered devices follow as two
 * more fields. Without them the standard texts apply, and packages before
 * 0.41.0 can read the row. This is data, never HTML or a format string. */
enum { PORTAL_MAX=5150 };
typedef struct {
    sqlite3_int64 revision;
    char data[PORTAL_MAX+1];
} PortalSettings;

/* Read the notice and preferences in one SQLite snapshot. */
int portal_display(sqlite3 *db,const Station *station,int today,Notice *out,PortalSettings *settings);
int portal_settings_init(sqlite3 *db);
int portal_settings_read(sqlite3 *db,PortalSettings *out);
int portal_settings_save(sqlite3 *db,const PortalSettings *reviewed);
int portal_settings_publish(sqlite3 *db,const PortalSettings *published);
/* Decoding uses caller-owned scratch space for the lifetime of the view. */
bool portal_decode(const char *data,char scratch[PORTAL_MAX+1],PortalPrefs *view);
bool portal_valid(const PortalPrefs *p);
#endif
