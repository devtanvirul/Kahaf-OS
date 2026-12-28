#ifndef KAHAF_BOT_PAGE_H
#define KAHAF_BOT_PAGE_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* One message of the bot with its buttons, and the words in it. */
enum Look { PLAIN, MAIN, GOOD, BAD };
void page_new(void);
/* Text with the marks of Telegram HTML. What people wrote goes through html(). */
__attribute__((format(printf,1,2))) void say(const char *format,...);
/* "Label: value" on a line of its own. */
__attribute__((format(printf,2,3))) void line(const char *label,const char *format,...);
void row(void);
/* data is what comes back when it is pressed, at most 64 bytes. */
__attribute__((format(printf,3,4))) void key(enum Look look,const char *label,const char *format,...);
/* The members text, parse_mode and reply_markup of a request. NULL if it was too long. */
const char *page_json(void);

/* These results stay until sixteen more were made. */
const char *html(const char *text);      /* also mends broken UTF-8 */
const char *shown(const char *text);     /* the same for a button */
const char *taka(int64_t amount);
const char *date(int64_t day);           /* 25/12/2026 */
const char *mac_text(const char *mac);
const char *khid(int64_t id);
const char *bytes_text(int64_t n);
__attribute__((format(printf,1,2))) const char *mix(const char *format,...);

/* What people type. Bengali digits count as digits. */
void typed(char *out,size_t size,const char *text); /* one line, no spaces around it */
bool read_whole(const char *text,int64_t most,int64_t *out);
bool read_mac(const char *text,char out[13]);
/* 5/2/2027, 05-02-27, 2027-02-05 or 5/2 for the nearest one. */
bool read_date(const char *text,int today,int *out);
/* The number of KH-011, kh 11 or #11, with bare also 11. 0 if it is none. */
int64_t read_khid(const char *text,bool bare);

int day_shift(int day,int by);
int day_between(int from,int to);
/* So many months on, on this day of the month or on its last one. */
int month_shift(int day,int months,int anchor);
size_t letters(const char *text);
#endif
