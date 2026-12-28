#ifndef KAHAF_BOT_JSON_H
#define KAHAF_BOT_JSON_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* As little JSON as the bot needs. A text is checked as a whole once. After
 * that a value is a pointer to its first sign in that text, NULL where there is
 * none, and every function takes NULL. */
enum { JSON_DEPTH=32 };
/* The value of a complete, valid text that ends with a zero, else NULL. */
const char *json_open(const char *text);
const char *json_get(const char *object,const char *key);
const char *json_item(const char *array,int n);
bool json_true(const char *value);
/* A whole number, also one that is written as a text. */
bool json_number(const char *value,int64_t *out);
/* Decoded UTF-8 with a zero behind. False for another kind of value, for a
 * zero inside and for a text that has no room. */
bool json_text(const char *value,char *out,size_t size);
/* Adds text as a quoted value. Returns the new length, or 0 without room. */
size_t json_quote(char *out,size_t used,size_t size,const char *text);
#endif
