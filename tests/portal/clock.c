/* Make the kernel clock state independent of the test host. */
#include <sys/timex.h>
int __wrap_adjtimex(struct timex *t);
int __wrap_adjtimex(struct timex *t)
{
    t->status=STA_UNSYNC;
    return TIME_ERROR;
}
