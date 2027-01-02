#ifndef KAHAF_PANEL_H
#define KAHAF_PANEL_H
#include <stdint.h>
#include <stdio.h>
#if defined(PANEL_MODE_LAB) && (!defined(PANEL_LIBRARY) || !defined(PANEL_REPORT_LAB) || defined(PANEL_PAYMENT_LAB) || defined(PAIR_REVIEW_LAB))
#error "Mode controls require a dedicated isolated listener"
#endif
#if defined(PANEL_PAYMENT_LAB) && (!defined(PANEL_REPORT_LAB) || defined(REPORT_GUEST) || !defined(PANEL_LIBRARY))
#error "Payment lab requires the isolated loopback report listener"
#endif
/* PANEL_BILLING is the packaged writer. It shares the reviewed payment routes
 * but uses the management listener, never the loopback or guest topology. */
#ifdef PANEL_BILLING
#if !defined(PANEL_LIBRARY) || defined(PANEL_REPORT_LAB) || defined(PANEL_PAYMENT_LAB) || \
    defined(PANEL_MODE_LAB) || defined(PAIR_REVIEW_LAB) || defined(REPORT_GUEST)
#error "The packaged billing panel cannot include lab listeners"
#endif
#define PANEL_REPORTS
#define PANEL_PAYMENTS
#endif
#ifdef PANEL_REPORT_LAB
#define PANEL_REPORTS
#endif
#ifdef PANEL_PAYMENT_LAB
#define PANEL_PAYMENTS
#endif
/* Router overview for the packaged workers. The lab workers do not answer it. */
#if defined(PANEL_BILLING) || (!defined(PANEL_REPORTS) && !defined(PANEL_MODE_LAB))
#define PANEL_STATUS
#endif
#ifdef PANEL_PAYMENTS
#define BODY_LIMIT 288
#else
#define BODY_LIMIT 256
#endif
/* One sealed backup part as hex, with its transfer handle and number. */
#define TRANSFER_LIMIT 8264
#define SECURITY "Cache-Control: no-store\r\n" GUARDS
#define GUARDS "Content-Security-Policy: default-src 'none'; style-src 'self'; script-src 'self'; img-src 'self'; font-src 'self'; connect-src 'self'; form-action 'none'; frame-ancestors 'none'; base-uri 'none'\r\n" \
    "X-Content-Type-Options: nosniff\r\nReferrer-Policy: no-referrer\r\n"


/* Unix time at which the certificate in use ends. 0 where there is none here. */
extern int64_t panel_certificate;
#ifdef PANEL_BILLING
#define FIRMWARE_LIMIT (40*1024*1024)
/* A place for the firmware file, or -1 if none may come now. */
int panel_upload(const char *cookie, const char *csrf);
void panel_upload_drop(void);
#endif
/* Caller validates TLS, authority, origin, method and framing. Body is
 * writable and has one extra byte for termination. The answer has neither a
 * length nor a Connection line: the caller adds both. */
int panel_request(FILE *out, const char *route, const char *cookie,
                  const char *csrf, char *body, size_t len);
#ifdef PANEL_BOT
#include <sys/types.h>
/* One packet to the worker, as the Telegram bot opens its session with it. */
ssize_t panel_exchange(const uint8_t *packet, size_t len, uint8_t *reply, size_t most);
#endif
#endif
