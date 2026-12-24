#ifndef KAHAF_PORTAL_SETTINGS_H
#define KAHAF_PORTAL_SETTINGS_H
#include "portal.h"

/* Seven UTF-8 fields in PortalPrefs order separated by ASCII US, then
 * a final US and '0' or '1'. Own texts for unregistered devices follow as two
 * more fields. Without them the standard texts apply, and packages before
 * 0.41.0 can read the row. After those the seconds of the reminder, when they
 * are not 10, which packages before 0.45.0 cannot read.
 * The standard message of the grace period is stored in its first wording, so
 * a row that nobody edited shows the present one, and earlier packages theirs. This is data, never HTML or a format string. */
enum { PORTAL_MAX=5150, CLOSE_AFTER=10, CLOSE_LEAST=5, CLOSE_MOST=60 };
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
