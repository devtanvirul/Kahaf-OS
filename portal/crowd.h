#ifndef KAHAF_PORTAL_CROWD_H
#define KAHAF_PORTAL_CROWD_H
#include <stdbool.h>
#include <stdint.h>

/* Phones behind the router of a customer all come from one address. A phone asks
 * whether it has internet when it joins a Wi-Fi, so each such check is taken for
 * a new connection and leads to the page. It must succeed later though:
 *   after a page of this router was closed, for AFTER_PAGE
 *   for a phone that ignored the page and asks again by itself. Android does
 *   that 10 minutes after its first check, so one check of the same kind may
 *   pass between LATE and LAST
 * Times are milliseconds of a clock that never goes back. */
enum { CROWD_ROUTERS=64, CROWD_CHECKS=32, LATE=570000, LAST=720000, SAME=20000 };
#ifndef AFTER_PAGE /* Shorter only in tests/portal_service.sh. */
#define AFTER_PAGE 30000
#endif

/* True if this check gets the answer of the real server, false if the page.
 * kind tells systems apart, not phones. With single a system may ask several
 * times for one connection, so checks within SAME count once. */
bool crowd_passes(uint32_t router,uint32_t kind,bool single,int64_t now);
void crowd_closed(uint32_t router,int64_t now);
void crowd_forget(void);
#endif
