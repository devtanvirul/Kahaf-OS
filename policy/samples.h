#ifndef KAHAF_SAMPLES_H
#define KAHAF_SAMPLES_H
#include "portal_settings.h"

/* Where a word of the portal stands in the panel, and the page that shows it.
 * host/words.js has the names of the groups. */
enum WordGroup { G_DUE, G_ENDED, G_ON, G_SENT, G_NEW, G_BLOCKED, G_LATER, G_BUTTONS, G_NOTES, G_LINK, G_GONE };
enum Sample { S_SOON, S_GRACE, S_ENDED, S_FORM, S_FORM_NAME, S_FORM_AMOUNT, S_FORM_LAST, S_WAIT, S_WAIT_ON, S_MISSED, S_PAID,
    S_ON, S_LAST, S_WELCOME, S_DONE, S_NEW, S_GUEST, S_GUEST_FULL, S_GUEST_WAIT, S_BLOCKED,
    S_MONTHS, S_MONTHS_FAR, S_MONTHS_LAST, S_MONTHS_MANY, S_MONTHS_ENDED,
    S_NOTE, S_NOTE_REFUSED, S_NOTE_STRANGE, S_NOTE_NOWHERE, S_NOTE_OLD, S_NOTE_BUSY, S_COUNT };

/* A page of the portal with an invented customer, from the functions that draw
 * the real ones. at is the time of the claim, today the day in Dhaka. The payment
 * part always shows, with a pattern where the owner has no QR, unless as_is. */
int portal_sample(FILE *out,enum Sample sample,const PortalPrefs *prefs,int today,int64_t at,bool as_is);
/* A pattern that looks like a payment QR and pays nobody. */
void sample_qr(PayQr *qr);
/* Prefs and words for a sample that the panel fills with its draft. Each text
 * is one sign from U+E000 on, by the number of the word, or from U+E100 on, by
 * the place in PortalPrefs. The WhatsApp button is on every page that can have
 * it, with the letter of the page as a class and "usual" where it shows without
 * an own choice. Its values follow, then WORD_ENDS. prefs keeps its
 * QR and seconds, and gets SAMPLE_PHONE and the phone of the customer. */
#define SAMPLE_PHONE "01700000000"
void sample_marks(PortalPrefs *prefs,Words *words);
#endif
