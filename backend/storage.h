#ifndef KAHAF_STORAGE_H
#define KAHAF_STORAGE_H
#include <sqlite3.h>
#include "billing.h"

enum Operation { INITIAL, PAY, CORRECT, UNDO, POLICY };
/* POLICY with basis PAID_END marks a receipt whose details were deleted. The
 * row keeps its number, date and account snapshot. See policy/records.h. */
enum StoreError { DB_ERROR = -1, MISSING = -2, EXISTS = -3 };
typedef struct {
    Account account;
    enum Operation op;
    enum Basis basis;
    uint64_t base_revision;
    int64_t amount;
    int months;
} Entry;

/* Append-only tariff changes. Owner zero is the default, 0 inherits,
 * 1 charges overdue days, 2 bills whole months only. */
#define TARIFF_SCHEMA "CREATE TABLE tariff(seq INTEGER PRIMARY KEY,owner INTEGER NOT NULL CHECK(owner>=0),day INTEGER NOT NULL,mode INTEGER NOT NULL CHECK(mode BETWEEN 0 AND 2),bill_day INTEGER NOT NULL CHECK(bill_day BETWEEN 0 AND 31),grace_day INTEGER NOT NULL CHECK(grace_day BETWEEN 0 AND 31)) STRICT"
typedef struct { int64_t seq; int mode, global, bill_day, grace_day, default_bill, default_grace; } Tariff;
int store_tariff(sqlite3 *db,int64_t owner,Tariff *out);
int store_schedule(sqlite3 *db,int64_t owner,int64_t seq,int day,int mode,int bill_day,int grace_day);
int store_tariff_save(sqlite3 *db,int64_t owner,int64_t seq,int day,int mode);

#define JOURNAL_SCHEMA "CREATE TABLE journal(seq INTEGER PRIMARY KEY,owner INTEGER NOT NULL,rev INTEGER NOT NULL,day INTEGER NOT NULL,kind INTEGER NOT NULL CHECK(kind BETWEEN 1 AND 6),amount INTEGER NOT NULL CHECK(amount>0),memo TEXT NOT NULL) STRICT"
typedef struct {
    uint64_t id,version,rev;
    int day,kind;
    int64_t amount;
    char memo[89];
    Plan after;
} Journal;
int store_journal(sqlite3 *db,Journal *entry,bool save);

/* One owned connection per worker. Close with sqlite3_close().
 * Returns billing Result or negative StoreError. Outputs valid only on OK. */
int store_open(const char *path, bool initialize, sqlite3 **out);
int store_create(sqlite3 *db, uint64_t id, Plan plan);
int store_latest(sqlite3 *db, uint64_t id, Entry *out);
/* Zero selects the latest entry. Otherwise require exactly before-1. */
int store_before(sqlite3 *db, uint64_t id, uint64_t before, Entry *out);
/* v2 only. Uses the same revision and request sequence as payments. */
int store_policy(sqlite3 *db, uint64_t id, uint64_t expected, uint64_t request,
                 int day, bool blocked, bool forced);
enum { PLAN_BATCH_MAX=50 };
typedef struct { uint64_t id,version,revision; Plan plan; int64_t seq; int rule; } PlanEdit;
/* Made by policy/payment_note.c in every store. A backup from before may lack them. */
#define CARD_SCHEMA "CREATE TABLE customer_card(seq INTEGER PRIMARY KEY,id INTEGER NOT NULL,day INTEGER NOT NULL,link INTEGER NOT NULL CHECK(link BETWEEN 0 AND 4),team TEXT NOT NULL,area TEXT NOT NULL,point TEXT NOT NULL,note TEXT NOT NULL) STRICT"
#define EDIT_SCHEMA "CREATE TABLE receipt_edit(seq INTEGER PRIMARY KEY,id INTEGER NOT NULL,rev INTEGER NOT NULL,day INTEGER NOT NULL,paid_day INTEGER NOT NULL,method INTEGER NOT NULL CHECK(method BETWEEN 1 AND 5),reference TEXT NOT NULL,reason TEXT NOT NULL) STRICT"
#define LABEL_SCHEMA "CREATE TABLE device_label(mac TEXT PRIMARY KEY,name TEXT NOT NULL) STRICT, WITHOUT ROWID"
#define PLAN_LOG "CREATE TABLE plan_batch(batch INTEGER NOT NULL,owner INTEGER NOT NULL,rev INTEGER NOT NULL,seq INTEGER NOT NULL,old_rule INTEGER NOT NULL,PRIMARY KEY(batch,owner)) STRICT, WITHOUT ROWID"
int store_batch(sqlite3 *db,const PlanEdit *edits,int count,int day);
/* Trusted writer only. Never deserialize an Entry from the browser. */
/* Reviewed policy changes append an immutable revision. Never accept credit from the caller. */
int store_plan(sqlite3 *db,uint64_t id,uint64_t profile_version,uint64_t revision,
               int day,Plan requested);
/* The plan that billing_postpone made from this revision, with its credit. */
int store_postpone(sqlite3 *db,uint64_t id,uint64_t profile_version,uint64_t revision,
                   int day,Plan reviewed);
/* current->cut and the cut of a preview: the last day that counts for the bill
 * of this payment, or 0. */
int store_preview(sqlite3 *db, const Account *current, int day, enum Operation op,
                  int64_t amount, enum Basis basis, Entry *out);
typedef int (*ReceiptHook)(sqlite3 *,const Entry *,bool,const void *);
int store_confirm_with(sqlite3 *db,const Entry *review,uint64_t profile_version,
                       int day,Entry *out,bool *duplicate,ReceiptHook hook,const void *context);
int store_confirm(sqlite3 *db, const Entry *review, uint64_t profile_version,
                  int day, Entry *out, bool *duplicate);
int store_apply(sqlite3 *db, uint64_t id, uint64_t expected, uint64_t request,
                int day, enum Operation op, int64_t amount, enum Basis basis,
                Entry *out);
#endif
