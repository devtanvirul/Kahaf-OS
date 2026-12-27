#ifndef KAHAF_GUEST_CODE_H
#define KAHAF_GUEST_CODE_H
#include "../backend/registry.h"

/* The code of a free customer. A new device that enters it on the customer
 * page is registered for that customer, up to the device limit.
 *
 * It is a row of portal_ack that is no acknowledgment: paid_through is
 * GUEST_ROW, which no date is, and seen_day holds the code as a number. A new
 * table would change the structure of the store, and backups are only accepted
 * with the very same structure. So copies made before this version, and an
 * earlier package that runs on these records, go on working. */
enum { GUEST_LEAST=4, GUEST_MOST=6, GUEST_ROW=-1 };
typedef struct {
    sqlite3_int64 owner;
    char code[GUEST_MOST+1];
} GuestCode;

/* Letters A-Z in either case and digits, Bengali ones too. Spaces and hyphens
 * are ignored. Returns the number that is stored, or 0 if this is no code. */
sqlite3_int64 guest_number(const char *text);
bool guest_text(sqlite3_int64 number,char out[GUEST_MOST+1]);
/* Customers that are not deleted, by id. Returns how many, or DB_ERROR. */
int guest_list(sqlite3 *db,sqlite3_int64 after,GuestCode *out,int most);
/* Zero removes the code. BAD_INPUT if the customer is not free, EXISTS if
 * another free customer has this code. */
int guest_save(sqlite3 *db,sqlite3_int64 owner,sqlite3_int64 number);
/* Is there any customer whose code works now? */
bool guest_offered(sqlite3 *db,int today);
/* MISSING without a customer for this code, DEVICE_LIMIT if it has no room.
 * The caller made sure that the address is the one of the asking device. */
int guest_join(sqlite3 *db,sqlite3_int64 number,const char *mac,int today);
#endif
