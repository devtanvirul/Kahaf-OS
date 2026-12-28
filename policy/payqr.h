#ifndef KAHAF_PAYQR_H
#define KAHAF_PAYQR_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* The owner's payment QR for the customer pages, and what stays reachable once
 * a plan has ended. One private file in the state directory, not a table: the
 * backups of every version need the same tables, see backend/STORAGE.md.
 *
 * The code is kept as its modules, row by row, highest bit first. No image and
 * no text of the owner's file ever reaches a page. */
enum { PAYQR_NAME=120, PAYQR_SIDE=97, PAYQR_BITS=(PAYQR_SIDE*PAYQR_SIDE+7)/8, PAYQR_HOSTS=300, PAYQR_NAMES=16,
       PAYQR_BYTES=5+PAYQR_NAME+PAYQR_BITS+PAYQR_HOSTS };
enum { QR_ON=1, QR_GRACE=2, QR_EXPIRED=4 };
enum { OPEN_ON=1, OPEN_BKASH=2, OPEN_NAGAD=4, OPEN_WHATSAPP=8 };
typedef struct {
    unsigned char shown,open; /* QR_ and OPEN_ bits */
    uint16_t pace;            /* kbit/s for each device after its plan has ended */
    unsigned char side;       /* modules in a row, 0 without a code */
    char name[PAYQR_NAME+1];  /* who receives the money */
    unsigned char bits[PAYQR_BITS];
    char hosts[PAYQR_HOSTS+1]; /* more names to keep open, one in a line */
} PayQr;

bool payqr_decode(const unsigned char in[PAYQR_BYTES],PayQr *out);
void payqr_encode(const PayQr *qr,unsigned char out[PAYQR_BYTES]);
/* The current directory is the state directory. Without a usable file nothing
 * is shown or open. False if there is a file that cannot be used. */
bool payqr_read(PayQr *out);
int payqr_save(const PayQr *qr); /* hold store_guard */
static inline bool payqr_dark(const PayQr *qr,unsigned x,unsigned y)
{
    unsigned at=y*qr->side+x;
    return qr->bits[at/8]>>(7-at%8)&1;
}
/* A small private file, replaced as a whole or not at all. */
bool private_write(const char *name,const char *draft,const unsigned char *data,size_t size);
/* Bytes read, or -1 without such a file. Never more than size. */
long private_read(const char *name,unsigned char *data,size_t size);
#endif
