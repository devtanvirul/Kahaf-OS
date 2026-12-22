#ifndef KAHAF_REGISTRY_H
#define KAHAF_REGISTRY_H
#include "storage.h"

/* Customer-network decisions only. No router side effects. */
enum Access { DENY, NOTICE_ONLY, ALLOW_GRACE, ALLOW };
enum Change { ENROLL=1, EDIT, ATTACH, REPLACE_MAC, DETACH, RETIRE };
/* Audit rows only. policy/records.c writes it, registry_change refuses it. */
enum { AUDIT_RECEIPTS=7 };
enum { DEVICE_LIMIT = -4 };
typedef struct {
    enum Change change;
    sqlite3_int64 customer, expected, request, device;
    int day;
    const char *name, *phone, *mac;
    int cap;
    Plan plan; /* ENROLL only */
} ChangeSet;

typedef struct {
    sqlite3_int64 id, version, request;
    int cap, count;
    char name[129], phone[33];
} Profile;

typedef struct {
    sqlite3_int64 id;
    char mac[13];
} Binding;

int registry_profile(sqlite3 *db, sqlite3_int64 id, Profile *out);
int registry_next_device(sqlite3 *db, sqlite3_int64 owner, sqlite3_int64 after,
                         Binding *out);
bool registry_mac(const char *src, char out[13]);
int registry_upgrade(sqlite3 *db);
int registry_change(sqlite3 *db, const ChangeSet *input);
/* RETIRE only. All of them or none, in one transaction. */
int registry_retire(sqlite3 *db, const ChangeSet *list, int count);
int registry_access(sqlite3 *db, const char *mac, int day, enum Access *result);
#endif
