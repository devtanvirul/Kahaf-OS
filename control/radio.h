#ifndef KAHAF_RADIO_H
#define KAHAF_RADIO_H

/* One request of RADIO_REQUEST bytes, one reply of RADIO_REPLY bytes. */
void radio_request(const unsigned char *in,unsigned char *out);
#endif
