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

/* A service that waits for a network says why, once per reason. why is NULL
 * while it runs. *last belongs to the caller and starts as NULL. */
static inline void waiting(const char *program,const char **last,const char *why)
{
    if (why==*last) return;
    *last=why;
    openlog(program,LOG_PID,LOG_DAEMON);
    if (why) syslog(LOG_WARNING,"Not started yet: %s",why);
    else syslog(LOG_NOTICE,"Started after waiting");
    closelog();
}

#endif
