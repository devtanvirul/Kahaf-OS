#ifndef KAHAF_SWITCHES_H
#define KAHAF_SWITCHES_H
#include "../backend/admin.h"
#include "../control/control.h"
#include <stddef.h>

/* The panel side of the root helper. 48 reads the three options. 53 changes
 * one: option, new value, value seen. Replies have CONTROL_REPLY bytes. 54
 * passes on one Wi-Fi request and has WIFI_REPLY bytes. */
enum { SWITCH_READ=48, SWITCH_SET=53, SWITCH_WIFI=54 };
size_t switches_request(Admin *admin,const unsigned char *in,size_t n,unsigned char *out,int64_t now);
#endif
