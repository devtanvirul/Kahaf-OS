#include "attempts.h"
#include <stddef.h>
#include <string.h>

/* Every wrong code of the last ten minutes. Never more than fit, because no
 * code is tried once they are full. */
static struct { int64_t until; uint8_t mac[6]; } wrong[ATTEMPTS_ALL];

bool attempts_spent(const uint8_t mac[6],int64_t now)
{
    int own=0,all=0;
    for (size_t i=0;i<ATTEMPTS_ALL;i++) {
        if (wrong[i].until<=now) continue;
        all++;
        own+=!memcmp(wrong[i].mac,mac,6);
    }
    return own>=ATTEMPTS_EACH || all>=ATTEMPTS_ALL;
}

void attempts_wrong(const uint8_t mac[6],int64_t now)
{
    for (size_t i=0;i<ATTEMPTS_ALL;i++) {
        if (wrong[i].until>now) continue;
        wrong[i].until=now+ATTEMPTS_MS;
        memcpy(wrong[i].mac,mac,6);
        return;
    }
}
