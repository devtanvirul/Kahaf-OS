#ifndef KAHAF_FIRMWARE_H
#define KAHAF_FIRMWARE_H
#include <sys/types.h>

/* A firmware file from the panel. See control.h for the bytes. */
void firmware_owner(uid_t uid);
void firmware_request(const unsigned char *in,unsigned char *out);
/* Milliseconds until firmware_tick has work, or -1. */
int firmware_wait(void);
void firmware_tick(void);
#endif
