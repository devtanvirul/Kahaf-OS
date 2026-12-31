#ifndef KAHAF_SWITCHES_H
#define KAHAF_SWITCHES_H
#include "../backend/admin.h"
#include "../control/control.h"
#include <stddef.h>

/* The panel side of the root helper. 48 reads the three options. 53 changes
 * one: option, new value, value seen. Replies have CONTROL_REPLY bytes. 54
 * and 55 pass on one Wi-Fi or DHCP request to the helper and its reply. 56 does
 * the same for the restart plan, 58 for the usage history and the mode, 59 for
 * the internet connection, 64 for a radio, 65 for the speed that customers
 * share, 66 for the guest Wi-Fi and 71 for customer routers from outside. */
enum { SWITCH_READ=48, SWITCH_SET=53, SWITCH_WIFI=54, SWITCH_DHCP=55, SWITCH_PLAN=56, SWITCH_KEEP=58, SWITCH_UPLINK=59,
       SWITCH_RADIO=64, SWITCH_LINE=65, SWITCH_GUEST=66, SWITCH_REACH=71 };
/* One request of the writer itself. False without an answer. */
bool switches_firmware(const unsigned char in[FIRMWARE_REQUEST],unsigned char out[FIRMWARE_REPLY]);
bool switches_known(unsigned char op);
size_t switches_request(Admin *admin,const unsigned char *in,size_t n,unsigned char *out,int64_t now);
#endif
