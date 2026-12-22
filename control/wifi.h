#ifndef KAHAF_WIFI_H
#define KAHAF_WIFI_H
#include <stdbool.h>

/* One request of WIFI_REQUEST bytes, one reply of WIFI_REPLY bytes. */
void wifi_request(const unsigned char *in,unsigned char *out);
/* A change that nobody confirmed goes back: at start, at stop and in time. */
bool wifi_start(void);
void wifi_stop(void);
void wifi_tick(void);
/* Milliseconds until wifi_tick has work, or -1. */
int wifi_wait(void);
#endif
