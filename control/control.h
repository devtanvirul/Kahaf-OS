#ifndef KAHAF_CONTROL_H
#define KAHAF_CONTROL_H

/* Private protocol between the billing writer and the root helper. One fixed
 * request per connection, no text and no path. Read: one byte. Change: four
 * bytes with option, new value and the value that the owner saw. Every reply
 * has five bytes: zero, result, options that are on, options that can be
 * turned on, and whether other changes to the configuration are waiting. */
enum { CONTROL_READ=1, CONTROL_SET=2, CONTROL_REPLY=5 };
enum ControlOption { CONTROL_TRAFFIC, CONTROL_PORTAL, CONTROL_POLICY, CONTROL_OPTIONS };
enum ControlResult { CONTROL_OK, CONTROL_REFUSED, CONTROL_STALE, CONTROL_WAITING,
                     CONTROL_NOT_READY, CONTROL_FAILED, CONTROL_ABSENT };

/* Wi-Fi of the customer interface. Every request has WIFI_REQUEST bytes:
 * action, index, revision (8), switches, security, name length, name (32), key
 * length, key (63). Only a change uses the fields after the index. An empty
 * key keeps the saved one. A reply never holds a key. Its bytes: zero,
 * result, networks, index, seconds left to confirm, revision (8), enabled,
 * security, flags, band (2, 5, 6 or 0), name length, name (32). */
enum { WIFI_READ=3, WIFI_SET=4, WIFI_KEEP=5, WIFI_UNDO=6, WIFI_REQUEST=109, WIFI_REPLY=50 };
enum WifiSecurity { WIFI_OPEN, WIFI_MIXED, WIFI_WPA3, WIFI_SAME=255 };
enum WifiResult { WIFI_OK, WIFI_REFUSED, WIFI_STALE, WIFI_WAITING, WIFI_NEEDS_KEY, WIFI_FAILED, WIFI_ABSENT, WIFI_NOTHING };
enum { WIFI_ON=1, WIFI_ISOLATE=2 };
enum { WIFI_HAS_KEY=1, WIFI_RADIO_OFF=2, WIFI_ISOLATED=4, WIFI_ADD_2GHZ=8, WIFI_ADD_5GHZ=16 };
/* The owner's personal Wi-Fi in the same form, on the management interface.
 * HOME_ADD takes the band (2 or 5) as its index and creates one network. The
 * two flags ADD in every reply tell on which bands it can. These networks lead
 * to the panel, so none may be open. WIFI_KEEP and WIFI_UNDO answer for them. */
enum { HOME_READ=30, HOME_SET=31, HOME_ADD=32 };
/* All radios of the router, with WifiResult. WIFI_KEEP and WIFI_UNDO
 * answer for a radio too: both live in the same file. A request has
 * RADIO_REQUEST bytes: action, index, revision (8), channel (0 for automatic),
 * Wi-Fi generation, width in MHz, power in dBm (0 for the maximum), country
 * (2, zero leaves it alone, or BD). RADIO_SAME
 * leaves one alone, generation and width only together. A reply: zero, result,
 * radios, index, seconds left, revision (8), band, channel, generation, width,
 * power, flags, country (2, zero when it is not set). RADIO_SAME there means
 * a value that is not shown. */
enum { RADIO_READ=22, RADIO_SET=23, RADIO_REQUEST=16, RADIO_REPLY=21, RADIO_SAME=255 };
enum { RADIO_OFF=1, RADIO_SHARED=2 };
/* Address assignment on the customer interface, with the same results. A
 * request has DHCP_REQUEST bytes: action, index, revision (8), enabled, first
 * address and number of addresses, counted from the start of the subnet (2
 * each), lease in minutes (2, zero keeps another form). A reply: zero, result,
 * pools, index, seconds left, revision (8), enabled, first, number, lease,
 * router address (4), prefix length. */
enum { DHCP_READ=7, DHCP_SET=8, DHCP_KEEP=9, DHCP_UNDO=10, DHCP_REQUEST=17, DHCP_REPLY=25 };
/* Restart of the router, with ControlResult. A request has SCHEDULE_REQUEST
 * bytes: action, new plan, plan that the owner saw. A plan has four bytes:
 * mode, day of the week from Sunday, hour, minute, in Dhaka time. A reply:
 * zero, result, saved plan, and whether the clock is set. */
enum { SCHEDULE_READ=11, SCHEDULE_SET=12, SCHEDULE_NOW=13, SCHEDULE_REQUEST=9, SCHEDULE_REPLY=7 };
enum { SCHEDULE_OFF, SCHEDULE_DAILY, SCHEDULE_WEEKLY };
/* Usage history. A request has KEEP_REQUEST bytes: action, full months to keep
 * (0 for all, or 3 to 120), and the value that the owner saw. A reply: zero,
 * result, saved months. */
enum { KEEP_READ=14, KEEP_SET=15, KEEP_REQUEST=3, KEEP_REPLY=3 };
/* Kahaf mode (0) or plain OpenWrt (1), in the same form. Plain mode pauses
 * the policy and portal services and keeps their switches. */
enum { MODE_READ=20, MODE_SET=21 };
/* Speed that all customers share. A request has LINE_REQUEST bytes: action,
 * download and upload in Mbit/s (2 each, zero for no queue), and both values
 * that the owner saw. A reply: zero, result, download, upload, and whether the
 * program for the queues is installed. */
enum { LINE_READ=24, LINE_SET=25, LINE_REQUEST=9, LINE_REPLY=7, LINE_LIMIT=9999 };
/* One Wi-Fi for visitors, with WifiResult. A request has GUEST_REQUEST bytes:
 * action, revision of all its files (8), on, name length, name (32), key
 * length, key (63). An empty key keeps the saved one. A reply never holds a
 * key: zero, result, seconds left, revision (8), flags, radios (switched on in
 * the low bits, switched off two bits higher), router address (4, zero while
 * there is no such network), name length, name (32). */
enum { GUEST_READ=26, GUEST_SET=27, GUEST_KEEP=28, GUEST_UNDO=29, GUEST_REQUEST=107, GUEST_REPLY=50 };
enum { GUEST_ON=1, GUEST_HAS_KEY=2, GUEST_FOREIGN=4, GUEST_NO_WAN=8 };
enum { GUEST_2GHZ=1, GUEST_5GHZ=2 };
/* Pages of customer routers through the owner's ZeroTier network, with
 * WifiResult. A request has KEEP_REQUEST bytes: action, on, and the value that
 * the owner saw. A reply: zero, result, on, what is missing (REACH_NO_TUNNEL,
 * REACH_NO_ZONE or 0), and the route that the owner enters at ZeroTier once:
 * network (4), prefix length, address of this router there (4). */
enum { REACH_READ=33, REACH_SET=34, REACH_REPLY=13 };
enum { REACH_NO_TUNNEL=1, REACH_NO_ZONE };
/* The internet connection, with WifiResult. A request has UPLINK_REQUEST
 * bytes: action, revision (8), type, address (4), prefix length, gateway (4),
 * two DNS servers (4 each, zero for none), then user name and password, each
 * with a length and UPLINK_TEXT bytes. An empty password keeps the saved one.
 * Then the hardware address (6) to show to the provider, zero for the router's
 * own, and the VLAN number (2) of the provider, zero for none. A reply never holds a password: zero, result, type (0 for another one),
 * seconds left, revision (8), address (4), prefix length, gateway (4), DNS (4
 * each), flags, present address (4), user name length, user name (UPLINK_TEXT),
 * the chosen hardware address (6, zero for the router's own) and the one in
 * use (6, zero when unknown), and the VLAN number (2). */
enum { UPLINK_READ=16, UPLINK_SET=17, UPLINK_KEEP=18, UPLINK_UNDO=19, UPLINK_TEXT=48,
       UPLINK_REQUEST=37+2*UPLINK_TEXT, UPLINK_REPLY=49+UPLINK_TEXT };
enum { UPLINK_DHCP=1, UPLINK_PPPOE, UPLINK_STATIC };
enum { UPLINK_HAS_SECRET=1, UPLINK_OTHER_DNS=2, UPLINK_LONG_USER=4, UPLINK_KNOWN=8, UPLINK_UP=16 };
/* A new firmware, with ControlResult. A request has FIRMWARE_REQUEST bytes:
 * action and the SHA-256 (32) that the owner confirmed, zero except for
 * FIRMWARE_WRITE. A reply: zero, result, phase, size (4), SHA-256 (32).
 * CONTROL_REFUSED after a check means that the system does not take this file
 * for this router, CONTROL_FAILED that there is no usable file. */
enum { FIRMWARE_READ=35, FIRMWARE_CHECK=36, FIRMWARE_WRITE=37, FIRMWARE_DROP=38, FIRMWARE_REQUEST=33, FIRMWARE_REPLY=39 };
enum { FIRMWARE_NONE, FIRMWARE_READY, FIRMWARE_WRITING, FIRMWARE_BROKEN };
#ifndef FIRMWARE_LEAST
#define FIRMWARE_LEAST (4*1024*1024)
#endif
#define FIRMWARE_MOST (40*1024*1024)
#ifndef CONTROL_DIR
#define CONTROL_DIR "/var/run/kahaf-control"
#endif
#define CONTROL_SOCKET CONTROL_DIR "/control.sock"
#endif
