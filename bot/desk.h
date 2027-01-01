#ifndef KAHAF_BOT_DESK_H
#define KAHAF_BOT_DESK_H
#include "../policy/bot_link.h"
#include <stdint.h>

/* The panel requests of host/, asked by the bot itself. They go through
 * native/panel/adapter.c to the billing worker, so every rule and check of the
 * panel holds here as well. A status is the one of HTTP: 200, 400 refused or
 * changed meanwhile, 403 no session, 404 missing, 409 the clock is not set,
 * 507 no storage, 503 no answer. A saving with 503 may have happened. */
enum { DONE=200, REFUSED=400, LOCKED=403, GONE=404, CLOCKLESS=409, FULL=507, LOST=503 };
enum { NAME_MOST=128, PHONE_MOST=32, UNLIMITED=2147483647, TOKEN_HEX=33 };
enum { MAC_SIZE=6, NICK=33, REFERENCE_MOST=192 };

void desk_key(const Stay *key);          /* NULL: none. Ends the session here. */
int desk_link(const char code[BOT_CODE],int64_t account,const char *name,int *result);

typedef struct {
    int64_t id,devices,cap,fee;
    int end;
    char state[8],name[NAME_MOST+1],phone[PHONE_MOST+1];
} Person;
/* The next customer after this number. GONE at the end. */
int desk_next(int64_t after,Person *out);
int desk_person(int64_t id,Person *out);

typedef struct { int64_t version; int today,cap; char name[NAME_MOST+1],phone[PHONE_MOST+1]; } Details;
int desk_profile(int64_t id,Details *out);
typedef struct { int64_t version,revision,fee,credit,end,grace; bool blocked,forced; } Terms;
int desk_terms(int64_t id,Terms *out);
typedef struct { int64_t version,revision,down,up,priority; } Speed;
int desk_speed(int64_t id,Speed *out);

/* The reviews give a token that desk_save takes within a minute. */
int desk_review_person(int64_t id,int64_t version,int64_t cap,int64_t fee,int end,int64_t grace,
                       const char *phone,const char *name,char token[TOKEN_HEX],int64_t *owner);
int desk_review_terms(int64_t id,const Terms *t,char token[TOKEN_HEX]);
int desk_review_speed(int64_t id,const Speed *s,char token[TOKEN_HEX]);
int desk_review_device(int64_t id,int64_t version,int64_t device,const char *old,const char *next,char token[TOKEN_HEX]);
int desk_save(int64_t id,const char *token);

typedef struct { int64_t revision,amount,months,fee,credit; int end; } Quote;
/* value months, or taka with whole false. waive gives the overdue days away. */
int desk_quote(int64_t id,int64_t value,bool whole,bool waive,Quote *out);
typedef struct { int64_t revision,op,amount,months,fee,credit,base; int day,end; char token[TOKEN_HEX]; } Booking;
/* The entry before this revision, or the last one with 0. */
int desk_entry(int64_t id,int64_t before,Booking *out);
int desk_note(int64_t id,int64_t revision,char method[8],char reference[REFERENCE_MOST+1]);
/* op is PAY, CORRECT or UNDO. */
int desk_review_payment(int64_t id,int64_t revision,int64_t amount,int op,bool waive,const char *method,
                        const char *reference,Booking *out);
int desk_save_payment(int64_t id,const Booking *review,Booking *out);

/* Pay next month. last 0 means the usual grace days. */
typedef struct { char token[TOKEN_HEX]; int end,last,months,from,anchor; int64_t due,then; } Later;
int desk_later(int64_t id,int64_t revision,int until,Later *out);
typedef struct { int64_t id,revision,fee,due; int end,last,months,anchor; bool on; } Promise;
int desk_promise(int64_t id,Promise *out); /* GONE without one */

typedef struct { int64_t owner,revision,at,amount,due; int day; bool grace,later,repeated; int refusals,method; char customer[NAME_MOST+1],name[121],last[5],tx[25]; } Report;
/* after 0 the first. left is how many more wait at least. */
const char *desk_way(int method); /* as the panel names it */
int desk_claim(int64_t after,Report *out,int *left);
int desk_refuse(const Report *claim,bool *known);

typedef struct { int64_t id; char mac[13]; } Device;
int desk_device(int64_t owner,int64_t after,Device *out);
typedef struct { char mac[13]; char name[NICK]; int64_t owner; int state; } Near;
/* Whom the router sees: 1 now, 2 recently, 3 only a lease. */
int desk_near(Near *out,int most,int *count);
typedef struct { char mac[13]; int64_t age; int day; } Seen;
int desk_seen(int64_t owner,Seen *out,int most,int *count);

typedef struct { int64_t first,last,elapsed,recorded,up,down,total; } Used;
typedef struct { int64_t id; Used used; } UsedRow;
/* token is empty for the first rows and again after the last ones. */
int desk_usage(int64_t owner,bool devices,int period,int back,char token[TOKEN_HEX],Used *sum,UsedRow rows[3],int *count);

int desk_codes(int64_t owner,char code[7]);
int desk_code(int64_t owner,const char *code,int *result);
typedef struct { char token[TOKEN_HEX]; int devices,receipts,end; int64_t credit,taka; int copy; } Closing;
int desk_close(int64_t owner,int64_t version,Closing *out);
int desk_closed(const char *token);
#endif
