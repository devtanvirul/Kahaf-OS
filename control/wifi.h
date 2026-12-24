#ifndef KAHAF_WIFI_H
#define KAHAF_WIFI_H
#include "lookup.h"

/* One request of WIFI_REQUEST bytes, one reply of WIFI_REPLY bytes. */
void wifi_request(const unsigned char *in,unsigned char *out);
/* The radios of the router. If asked, also whether each one carries another
 * network than those of the customers. */
int wifi_radios(char out[ZONES][64],bool shared[ZONES]);
#endif
