#ifndef KAHAF_SETTING_H
#define KAHAF_SETTING_H
#include "control.h"

/* Saves one option of kahaf.main, unless somebody else has unsaved changes. */
enum ControlResult setting_save(const char *option,const char *value);
/* How long usage history stays. KEEP_REQUEST bytes in, KEEP_REPLY bytes out. */
void mode_request(const unsigned char *in,unsigned char *out);
void keep_request(const unsigned char *in,unsigned char *out);
void line_request(const unsigned char *in,unsigned char *out);
#endif
