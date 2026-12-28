#ifndef KAHAF_BOT_TELEGRAM_H
#define KAHAF_BOT_TELEGRAM_H
#include <stdbool.h>
#include <stddef.h>

/* Requests to api.telegram.org and nowhere else. The router asks, so nothing
 * has to be open for the outside. The certificate has to be valid for that name.
 * One connection is kept and used again. */
enum { REPLY_MOST=256*1024 };
/* True ends the waiting of telegram_call early, for example for a new token. */
typedef bool (*Interrupt)(void);
bool telegram_start(void);
void telegram_token(const char *token);
/* The HTTP status, or 0 without a whole answer. The answer is a text that ends
 * with a zero and stays until the next call. Never writes the token anywhere. */
int telegram_call(const char *method,const char *body,int seconds,Interrupt stop,const char **reply);
void telegram_close(void);
#endif
