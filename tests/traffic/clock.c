#define _GNU_SOURCE
/* Test link only (--wrap=adjtimex). A disposable runner may have no time
 * server. The untouched build is started once to prove that it waits. */
#include <sys/timex.h>
int __wrap_adjtimex(struct timex *t);
int __wrap_adjtimex(struct timex *t) { t->status=STA_PLL|STA_UNSYNC; return TIME_ERROR; }
