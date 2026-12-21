#ifndef KAHAF_PAYMENT_NOTE_H
#define KAHAF_PAYMENT_NOTE_H
#include "../backend/storage.h"
#include <stddef.h>
enum { NOTE_BYTES=192 };
typedef struct {
    unsigned char method;
    char reference[NOTE_BYTES+1];
} PaymentNote;

int note_init(sqlite3 *db);
bool panel_text(const char *text,size_t capacity,int limit);
bool note_valid(const PaymentNote *note);
int note_read(sqlite3 *db,sqlite3_int64 owner,sqlite3_int64 revision,PaymentNote *out);
int note_save(sqlite3 *db,const Entry *entry,bool exists,const void *context);
#endif
