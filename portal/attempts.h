#ifndef KAHAF_PORTAL_ATTEMPTS_H
#define KAHAF_PORTAL_ATTEMPTS_H
#include <stdbool.h>
#include <stdint.h>

/* Against guessing guest codes. A device may be wrong five times in ten
 * minutes. A phone can invent new addresses, so all devices together have a
 * limit too: at most 60 guesses in ten minutes, of 36^4 codes or more. Only
 * wrong codes count. Nothing is stored. Times as in crowd.h. */
enum { ATTEMPTS_EACH=5, ATTEMPTS_ALL=60, ATTEMPTS_MS=600000 };
bool attempts_spent(const uint8_t mac[6],int64_t now);
void attempts_wrong(const uint8_t mac[6],int64_t now);
#endif
