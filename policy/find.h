#ifndef KAHAF_FIND_H
#define KAHAF_FIND_H
#include "../backend/admin.h"
#include <stddef.h>

/* Search in all accounts at once, so the browser reads only the matches. The
 * request adds the customer to continue after (8), an account state (enum
 * State, 0 for all, FIND_ATTENTION for grace and expired) and up to FIND_TEXT
 * bytes of UTF-8. The text can be part of a name, number or phone, or of a
 * MAC address. KH-1 also finds KH-001. A phone matches by its digits, with or without 880. Reply: status, matches, whether more follow, customers (8 each). */
enum { FIND=69, FIND_TEXT=119, FIND_ATTENTION=6, FIND_PAGE=25, FIND_REPLY=3+FIND_PAGE*8 };
size_t find_request(Admin *admin,sqlite3 *db,const unsigned char *in,size_t n,
                    unsigned char *out,int64_t now,int today);

/* The names of customers with a registered device, for lists of devices. The
 * request adds the customer to continue after (8). Reply: status, whether more
 * follow, then customer (8), length (1) and name, one behind the other. The
 * rest is zero, and no customer has the number 0. */
enum { NAMES=73, NAMES_REPLY=1611 };
size_t names_request(Admin *admin,sqlite3 *db,const unsigned char *in,size_t n,
                     unsigned char *out,int64_t now);
#endif
