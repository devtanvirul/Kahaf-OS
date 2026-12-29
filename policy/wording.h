#ifndef KAHAF_WORDING_H
#define KAHAF_WORDING_H
#include "../backend/admin.h"
#include "words.h"
#include <stddef.h>
#include <stdint.h>

/* The words of the customer pages for the signed-in owner. Every request:
 * version, operation, ticket (64), body. Reply of the first and the last one:
 * zero, size of the whole (2), a mark of it (4), and up to WORDING_PART bytes
 * from the offset, then zeros. Parts with two marks are never joined.
 *
 * WORDS_READ  offset (2). The whole: number of words (1), and for each one its
 *             group and sample page (1 each), 1 if it can be hidden and 2 more
 *             if the owner wrote it, most letters (2), then label, standard text
 *             and own text, each with its bytes (2) in front.
 * WORDS_SAVE  offset (2), 1 with the last part, up to WORDS_PART bytes of the
 *             list in words.h, without its mark. The parts come in order and
 *             only the last one changes anything. Reply: zero, 1.
 * WORDS_PAGE  sample page (1), and 128 more for the QR as it is set up, offset (2). The whole: its <main>, with a mark in
 *             place of each text as in samples.h. */
enum { WORDS_READ=94, WORDS_SAVE, WORDS_PAGE, WORDING_REPLY=1611, WORDING_PART=WORDING_REPLY-7, WORDS_PART=110 };
typedef struct { size_t used; int64_t started; unsigned char data[WORDS_MAX]; } WordsDraft;
/* room: false if the disk is too full to write. today is in Dhaka, time is Unix time. */
size_t wording_request(WordsDraft *draft,Admin *admin,sqlite3 *db,const unsigned char *in,size_t n,unsigned char *out,
                       int64_t now,int64_t time,int today,bool room);
#endif
