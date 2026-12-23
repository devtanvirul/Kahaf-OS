#ifndef KAHAF_REFUSE_H
#define KAHAF_REFUSE_H

#include <syslog.h>

/* A service that cannot start says why in the system log, where LuCI shows it.
 * Fixed texts only: no path of a caller, no name and no secret. Returns the
 * exit code. */
static inline int refuse(const char *program,const char *why)
{
    openlog(program,LOG_PID,LOG_DAEMON);
    syslog(LOG_ERR,"Not started: %s",why);
    closelog();
    return 1;
}

#endif
