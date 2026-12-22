#ifndef KAHAF_SCHEDULE_H
#define KAHAF_SCHEDULE_H

/* One request of SCHEDULE_REQUEST bytes, one reply of SCHEDULE_REPLY bytes. */
void schedule_request(const unsigned char *in,unsigned char *out);
/* Restarts the router when it is time or when the owner asked for it. */
void schedule_tick(void);
/* Milliseconds until schedule_tick should look again, or -1. */
int schedule_wait(void);
#endif
