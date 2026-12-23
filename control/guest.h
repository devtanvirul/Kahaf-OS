#ifndef KAHAF_GUEST_H
#define KAHAF_GUEST_H

/* One request of GUEST_REQUEST bytes, one reply of GUEST_REPLY bytes. */
void guest_request(const unsigned char *in,unsigned char *out);
#endif
