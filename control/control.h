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
#ifndef CONTROL_DIR
#define CONTROL_DIR "/var/run/kahaf-control"
#endif
#define CONTROL_SOCKET CONTROL_DIR "/control.sock"
#endif
