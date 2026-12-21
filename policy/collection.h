#ifndef KAHAF_COLLECTION_H
#define KAHAF_COLLECTION_H
#include "../backend/admin.h"
#include "payment_note.h"

enum { RECEIPT_LIMIT=3, COLLECTION_TOKEN=16 };
typedef struct {
    sqlite3_int64 owner,revision,amount,credit;
    int day,end,months,operation,reversed;
} CollectionRow;
typedef struct {
    uint64_t collected,due,free_plans,credit;
    CollectionRow rows[RECEIPT_LIMIT];
    int count;
    bool more;
} CollectionPage;
typedef struct {
    sqlite3_int64 version,changes,owner,revision,filter_owner;
    int day,filter,today;
    int64_t expires;
    unsigned char token[COLLECTION_TOKEN];
    Ticket session;
    char query[NOTE_BYTES+1];
    uint64_t collected,due,free_plans,credit;
} CollectionWalk;

int collection_index(sqlite3 *db);
int collection_search(const char *query,sqlite3 *db, Admin *admin, const Ticket *ticket, int64_t now,
                    int today, sqlite3_int64 owner, int filter, const unsigned char *token,
                    CollectionWalk *walk, CollectionPage *out);
int collection_read(sqlite3 *db, Admin *admin, const Ticket *ticket, int64_t now,
                    int today, sqlite3_int64 owner, int filter, const unsigned char *token,
                    CollectionWalk *walk, CollectionPage *out);
#endif
