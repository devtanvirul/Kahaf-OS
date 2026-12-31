#ifndef KAHAF_RECORDS_H
#define KAHAF_RECORDS_H
#include "../backend/admin.h"
#include "backups.h"

/* Deleting a receipt is not a reversal. The ledger row stays as an anonymous
 * account event with the same number, date, balance and paid-through date, so
 * revisions, later corrections, undo and restore keep working. Amount, months,
 * operation and payment details are removed. A reversal instead appends a row
 * that changes the balance. No table or index changes.
 * Closing customers uses RETIRE. Their receipts and numbers stay. */
enum { RECORDS_PICK=50, RECORDS_LIMIT=500 };
typedef struct { int64_t owner,revision; } ReceiptKey;
typedef struct { sqlite3_int64 owner,version; } AccountKey;
typedef struct {
    int count,reversed,kept,added,customers,first,last;
    int64_t taka,month;
} ReceiptImpact;
typedef struct {
    int devices,receipts,end;
    int64_t credit,taka;
    uint64_t revision;
    sqlite3_int64 request;
} CloseImpact;
/* What a confirmation does to the backups. Slot 1 can already hold the exact
 * live records, for example right after a manual backup. */
enum CopyPlan { COPY_CURRENT, COPY_ADD, COPY_REPLACE };
typedef struct {
    enum CopyPlan plan;
    BackupInfo slots[BACKUP_COUNT];
} CopyState;
enum RecordKind { RECORD_NONE, RECORD_RECEIPTS, RECORD_CUSTOMER };
typedef struct {
    Ticket ticket;
    unsigned char token[16];
    int64_t deadline;
    enum RecordKind kind;
    int day,accounts;
    ReceiptKey keys[RECORDS_LIMIT];
    ReceiptImpact receipts;
    AccountKey owners[RECORDS_PICK];
    CloseImpact parts[RECORDS_PICK],closing; /* closing is the sum, with the latest end */
    CopyState copy;
} RecordReview;

void records_clear(RecordReview *review);
/* The live records as they are now are in backup 1, or get there. */
int records_saved(sqlite3 *db,const char *path);
/* Selected receipts. Earlier versions replaced by a selected correction are
 * included, or they would count as collected again. A receipt that can still
 * be corrected or reversed is left out and counted in kept. */
int records_pick(RecordReview *review,Admin *admin,const Ticket *ticket,sqlite3 *db,
                 const char *path,int64_t now,int today,const ReceiptKey *keys,int count);
/* Every deletable receipt up to one date, for one customer or all (0). Above
 * RECORDS_LIMIT only the count is set and nothing can be confirmed. */
int records_until(RecordReview *review,Admin *admin,const Ticket *ticket,sqlite3 *db,
                  const char *path,int64_t now,int today,sqlite3_int64 owner,int until);
/* Up to RECORDS_PICK different customers, all or none. */
int records_close(RecordReview *review,Admin *admin,const Ticket *ticket,sqlite3 *db,
                  const char *path,int64_t now,int today,const AccountKey *owners,int count);
/* Checks everything again, then saves a verified backup unless slot 1 already
 * matches, then deletes in one transaction. Always consumes the review.
 * EXISTS: storage failed and nothing was deleted. DB_ERROR: state unknown. */
int records_confirm(RecordReview *review,Admin *admin,const Ticket *ticket,sqlite3 *db,
                    const char *path,int64_t now,int today,const unsigned char token[16],
                    enum RecordKind *kind,int *count);
#endif
