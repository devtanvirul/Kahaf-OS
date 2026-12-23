#ifndef KAHAF_MANAGEMENT_H
#define KAHAF_MANAGEMENT_H
/* Trusted supervisor only. Supply dedicated Linux L3 devices, never HTTP input.
 * Returns a bound, non-listening TCP fd or -1. The caller owns the fd. */
int management_socket(const char *mgmt, const char *customer,
                      const char *address, int port);
/* 1 while the device is up and holds this address. */
int management_address(const char *mgmt, const char *address);
#endif
