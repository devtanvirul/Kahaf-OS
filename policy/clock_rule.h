#ifndef KAHAF_CLOCK_RULE_H
#define KAHAF_CLOCK_RULE_H
#include <stdbool.h>
#include <sys/timex.h>

/* One rule for every program: has a time service set this clock since boot?
 * The kernel starts with STA_UNSYNC and without STA_PLL. BusyBox ntpd sets
 * STA_PLL on its first small correction but leaves maxerror at its limit, so
 * the kernel raises STA_UNSYNC again within a second and adjtimex returns
 * TIME_ERROR on a healthy router. STA_PLL stays until a reboot. Other daemons
 * may skip STA_PLL and clear STA_UNSYNC instead. Needs _DEFAULT_SOURCE. */
static inline bool clock_rule(int status)
{
    return !(status&STA_CLOCKERR) && ((status&STA_PLL) || !(status&STA_UNSYNC));
}
#endif
