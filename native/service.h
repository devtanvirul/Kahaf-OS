#ifndef KAHAF_SERVICE_H
#define KAHAF_SERVICE_H
#include <stdbool.h>
#include <stddef.h>

#if defined(PAYMENT_WRITER_LAB) || defined(BILLING_WRITER)
enum { INPUT=285, OUTPUT=211 };
#else
enum { INPUT=258, OUTPUT=211 };
#endif
typedef size_t (*Request)(void *, unsigned char *, size_t, unsigned char *);
bool service_loop(const char *runtime, Request handle, void *context);
#endif
