/* Make the kernel clock state independent of the test host. While the mark
 * exists, report what BusyBox ntpd leaves behind on a healthy router. */
#include <sys/timex.h>
#include <unistd.h>
int __wrap_adjtimex(struct timex *t);
int __wrap_adjtimex(struct timex *t)
{
    t->status=STA_UNSYNC|(access(CLOCK_MARK,F_OK) ? 0 : STA_PLL);
    return TIME_ERROR;
}
