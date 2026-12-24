#ifndef KAHAF_PORTAL_HTTP_H
#define KAHAF_PORTAL_HTTP_H
#include <stdbool.h>
#include <stddef.h>

enum { HEAD_MAX=8192, TOKEN=32, ACK_BYTES=TOKEN+6 };
/* The notice, the notice without a countdown, the end of the reminder, and its button. */
enum Route { HOME, BILL, DONE, ACK };
typedef struct {
    size_t head;
    enum Route route;
    /* A request for another site: its address, and if a phone or computer
     * asks there whether it has internet. */
    const char *site,*path;
    bool check;
    bool browser;       /* A page is wanted, so somebody looks at it. */
    const char *agent;  /* The name of the program, or empty. */
} Ask;

/* Returns 0 until the head is complete, 200 for one of the supported
 * requests, 302 for a page of another site, or an error status. Writes separators into data once complete.
 * host is the only accepted authority. Nothing here identifies a customer. */
int http_head(char *data,size_t used,const char *host,Ask *out);
#endif
