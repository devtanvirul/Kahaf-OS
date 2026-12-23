#ifndef KAHAF_WIFI_H
#define KAHAF_WIFI_H
#include "lookup.h"

/* One request of WIFI_REQUEST bytes, one reply of WIFI_REPLY bytes. */
void wifi_request(const unsigned char *in,unsigned char *out);
/* The radios of the customer networks, each once. */
int wifi_radios(char out[ZONES][64]);
/* Whether a radio also carries a network that is not one of those. */
bool wifi_shared(const char *radio);
#endif
