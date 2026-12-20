#ifndef KAHAF_PANEL_H
#define KAHAF_PANEL_H
#include <stdio.h>
#define SECURITY "Connection: close\r\nCache-Control: no-store\r\n" \
    "Content-Security-Policy: default-src 'none'; style-src 'self'; script-src 'self'; connect-src 'self'; form-action 'none'; frame-ancestors 'none'; base-uri 'none'\r\n" \
    "X-Content-Type-Options: nosniff\r\nReferrer-Policy: no-referrer\r\n"


/* Caller validates TLS, authority, origin, method and framing. Body is
 * writable and has one extra byte for termination. One request per child. */
int panel_request(FILE *out, const char *route, const char *cookie,
                  const char *csrf, char *body, size_t len);
#endif
