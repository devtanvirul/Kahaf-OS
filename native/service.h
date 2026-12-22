#ifndef KAHAF_SERVICE_H
#define KAHAF_SERVICE_H
#include <stdbool.h>
#include <stddef.h>

#ifdef BILLING_WRITER
/* Room for one sealed backup part with its ticket, handle and number. */
enum { INPUT=4198, OUTPUT=4113 };
#elif defined(PAYMENT_WRITER_LAB)
enum { INPUT=285, OUTPUT=211 };
#else
enum { INPUT=258, OUTPUT=211 };
#endif
typedef size_t (*Request)(void *, unsigned char *, size_t, unsigned char *);
bool service_loop(const char *runtime, Request handle, void *context);
/* Also calls idle about twice a second while no request is waiting. */
bool service_loop_idle(const char *runtime, Request handle, void (*idle)(void *), void *context);
#endif
