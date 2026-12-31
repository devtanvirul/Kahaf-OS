#ifndef KAHAF_PORTAL_H
#define KAHAF_PORTAL_H
#include "../backend/registry.h"
#include <stdio.h>
#include "leases.h"
#include "payqr.h"
#include "claims.h"
#include "words.h"

/* Resolve this binding on the trusted customer interface. Never take a
 * device ID, MAC, account or calendar date from a browser request. */
typedef struct {
    sqlite3_int64 owner,device;
    char mac[13];
} Station;

typedef struct {
    const char *brand,*support,*contact;
    const char *grace_title,*grace_message,*expired_title,*expired_message;
    bool show_phone;
    const char *start_title,*start_message; /* For a device that is not registered. */
    int seconds; /* The reminder in the grace period goes away after this time. */
    const PayQr *qr; /* The payment QR and what stays open, or NULL. */
    const Words *words; /* The own words of the owner, or NULL for the standard ones. */
} PortalPrefs;

typedef struct {
    enum Access access;
    Station station;
    bool pending;
    int due,end;   /* The day the internet ends or ended, and the last paid day. */
    int days,left; /* Full days since the bill was due, and until due, or until the end of an active plan. -1 without an end. */
    sqlite3_int64 version,settings_revision;
    uint64_t revision;
    int64_t fee,credit;
    int extra_days;     /* Days with internet since the bill was due, and their price. */
    int64_t extra,bill; /* bill is what buys the next month today: fee and extra without the credit. */
    char name[129],phone[33];
    int periods; /* Full billing periods, independent of a promise. */
    int months; /* Unpaid months of a customer who pays next month, otherwise 0. */
    Plan plan;  /* Only with these months, for their dates. */
    int64_t paid; /* An active customer's payment, if it was the last change. */
    bool spent; /* Too many payments of today were not found, so no further claim. */
} Notice;

int portal_resolve(sqlite3 *db,LeaseTable *leases,uint64_t now,uint32_t peer,
                   const uint8_t mac[6],Station *out);
int portal_init(sqlite3 *db);
int portal_read(sqlite3 *db,const Station *station,int today,Notice *out);
int portal_ack(sqlite3 *db,const Station *station,int today,const Notice *displayed);
int portal_render(FILE *out,const Notice *notice,const PortalPrefs *prefs);
/* PAGE_PREVIEW has no way on. PAGE_OPEN is the page of the portal with a button in the
 * grace period. PAGE_TIMED is the reminder with a countdown: the caller sends the
 * browser to /done after prefs->seconds. With a token, 32 lowercase hex digits,
 * the button records that the customer has read it. */
/* PAGE_BRIEF is for an expired customer who pays next month: the months first,
 * and the payment QR behind a button. */
enum PortalView { PAGE_PREVIEW, PAGE_OPEN, PAGE_TIMED, PAGE_BRIEF };
int portal_render_page(FILE *out,const Notice *notice,const PortalPrefs *prefs,enum PortalView view,const char *token);
/* The end of the reminder. bill offers the notice once more. */
int portal_render_done(FILE *out,const PortalPrefs *prefs,bool bill);
/* The internet works and nothing is due: an active or a free customer. */
/* welcome: the device has just joined with a guest code. */
int portal_render_on(FILE *out,const Notice *notice,const PortalPrefs *prefs,bool welcome);
/* Without internet and without a bill: a blocked customer, or NULL for a device
 * that is not registered yet. The address is the one the router sees for this
 * very device, or NULL. guest is for a new device only: a link to the field for
 * a guest code, the field itself, or the field with the reason why not. */
enum GuestView { GUEST_NONE, GUEST_LINK, GUEST_FIELD, GUEST_WRONG, GUEST_FULL, GUEST_WAIT };
int portal_render_off(FILE *out,const PortalPrefs *prefs,const Notice *blocked,const uint8_t mac[6],enum GuestView guest);
/* Three fields about a payment that the customer sent: name, amount and the last
 * digits of the number. typed holds what was entered before, why what is wrong
 * with it. NULL and W_NONE for an empty form. */
typedef struct { char name[CLAIM_NAME+1],amount[64],last[64],tx[64]; int method; } Typed;
int portal_render_tell(FILE *out,const Notice *notice,const PortalPrefs *prefs,const Typed *typed,enum Word why);
/* What became of it: the owner has to look, has found it, or has not. */
enum ClaimView { CLAIM_LOOKING, CLAIM_FOUND, CLAIM_MISSED };
int portal_render_claim(FILE *out,const Notice *notice,const PortalPrefs *prefs,const Claim *claim,enum ClaimView view);
/* Whether this customer gets the payment QR. */
bool portal_pays(const PortalPrefs *prefs,enum Access access);
/* A page without a customer: unknown, busy or nothing to show. prefs may be NULL. */
int portal_render_note(FILE *out,const PortalPrefs *prefs,enum Word title,enum Word words);
#endif
