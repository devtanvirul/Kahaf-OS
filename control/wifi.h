#ifndef KAHAF_WIFI_H
#define KAHAF_WIFI_H

/* One request of WIFI_REQUEST bytes, one reply of WIFI_REPLY bytes. */
void wifi_request(const unsigned char *in,unsigned char *out);
#endif
