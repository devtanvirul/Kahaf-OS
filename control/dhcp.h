#ifndef KAHAF_DHCP_H
#define KAHAF_DHCP_H

/* One request of DHCP_REQUEST bytes, one reply of DHCP_REPLY bytes. */
void dhcp_request(const unsigned char *in,unsigned char *out);
#endif
