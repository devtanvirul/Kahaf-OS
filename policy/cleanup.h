#ifndef KAHAF_CLEANUP_H
#define KAHAF_CLEANUP_H
#include <stdint.h>
#include "../backend/admin.h"

/* Deletes daily usage up to one date, for one customer or all (0). The
 * collector keeps running: it writes through short transactions of its own,
 * and its cursors are not touched. Usage is in no backup, so this is final. */
enum { CLEANUP_ROWS=50000 };
typedef struct {
    int days,customers,first,last;
    int64_t rows,up,down;
} CleanupImpact;
typedef struct {
    Ticket ticket;
    unsigned char token[16];
    int64_t deadline;
    sqlite3_int64 owner;
    int until;
    bool ready;
    CleanupImpact impact;
} CleanupReview;

void cleanup_clear(CleanupReview *review);
/* The last day that can be deleted: two days ago. The collector can still add
 * to yesterday. Zero if today is not a date. */
int cleanup_latest(int today);
/* Without rows, or above CLEANUP_ROWS, nothing can be confirmed. */
int cleanup_review(CleanupReview *review,Admin *admin,const Ticket *ticket,sqlite3 *usage,
                   int64_t now,int today,sqlite3_int64 owner,int until);
/* Reads the selection again and deletes it in one transaction. Always consumes
 * the review. usage is a writable connection to the same file, with hours.db
 * attached as "hours" if there is one.
 * EXISTS: busy or out of space, nothing deleted. DB_ERROR: state unknown. */
int cleanup_confirm(CleanupReview *review,Admin *admin,const Ticket *ticket,sqlite3 *usage,
                    int64_t now,const unsigned char token[16],int *days);
#endif
