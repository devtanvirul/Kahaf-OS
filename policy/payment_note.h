#ifndef KAHAF_PAYMENT_NOTE_H
#define KAHAF_PAYMENT_NOTE_H
#include "../backend/storage.h"
enum { NOTE_BYTES=192 };
typedef struct {
    unsigned char method;
    char reference[NOTE_BYTES+1];
} PaymentNote;

int note_init(sqlite3 *db);
bool note_valid(const PaymentNote *note);
int note_read(sqlite3 *db,sqlite3_int64 owner,sqlite3_int64 revision,PaymentNote *out);
int note_save(sqlite3 *db,const Entry *entry,bool exists,const void *context);
#endif
