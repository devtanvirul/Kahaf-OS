#ifndef KAHAF_TOOL_H
#define KAHAF_TOOL_H
#include <stdbool.h>
#include <stddef.h>

#ifndef UCI
#define UCI "/sbin/uci"
#endif
/* Fixed program, no shell, no inherited environment, bounded time and output.
 * Text for the program's input stays out of the process list. */
bool run(char *const args[],const char *in,char *out,size_t size);
/* The same with its own limit instead of the usual 20 seconds. */
bool run_for(char *const args[],const char *in,char *out,size_t size,int seconds);
/* Empty when the option is missing. */
void get(const char *key,char out[64]);
/* Somebody has edits of this configuration that are not saved, on the command
 * line or in an open LuCI session, or this cannot be read. */
bool unsaved(const char *config);
#endif
