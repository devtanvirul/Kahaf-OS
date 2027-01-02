#ifndef KAHAF_PORTAL_HTTP_H
#define KAHAF_PORTAL_HTTP_H
#include <stdbool.h>
#include <stddef.h>

enum { HEAD_MAX=8192, TOKEN=32, ACK_BYTES=TOKEN+6,
       BODY_BYTES=96, /* A guest code in Bengali digits takes 77. */
       FORM_BYTES=760 }; /* 40 Bengali letters take 360, amount and digits 200, the transaction ID 110. */
/* The notice, the notice without a countdown, the end of the reminder, the field for a
 * guest code, the page after it, the fields for a payment, the page after them, and
 * three forms: the button, the code and the payment.
 * A picture or font of the page has a route too. */
enum Route { HOME, BILL, DONE, GUEST, WELCOME, PAID, SENT, ACK, JOIN, TELL, PICTURE };
typedef struct {
    size_t head,body;   /* Bytes of the body, for the three forms only. */
    enum Route route;
    int file;           /* The place in look_files, for a picture. */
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
