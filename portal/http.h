#ifndef KAHAF_PORTAL_HTTP_H
#define KAHAF_PORTAL_HTTP_H
#include <stdbool.h>
#include <stddef.h>

enum { HEAD_MAX=8192, TOKEN=32, ACK_BYTES=TOKEN+6 };
typedef struct {
    size_t head;
    bool ack;
} Ask;

/* Returns 0 until the head is complete, 200 for one of the two supported
 * requests, 302 for a page of another site, or an error status. Writes separators into data once complete.
 * host is the only accepted authority. Nothing here identifies a customer. */
int http_head(char *data,size_t used,const char *host,Ask *out);
#endif
