#ifndef KAHAF_LOOKUP_H
#define KAHAF_LOOKUP_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { ZONES=8, SECTIONS=32 };
/* A name that is safe in a uci script. */
bool word(const char *s);
/* One option from the output of uci show. False when it is missing, a list or
 * too long. */
bool option(const char *text,const char *config,const char *section,const char *name,char *out,size_t size);
/* Prints section number i of a type and finds its name. */
bool show(const char *config,const char *type,int i,char *text,size_t size,char section[64]);
/* All options of one section by its key, such as firewall.name, or nothing. */
bool section(const char *key,char text[2048]);
bool equals(const char *text,const char *config,const char *name,const char *key,const char *wanted);
/* Address of an interface from the output of uci show, with /prefix or with a
 * separate netmask. */
bool subnet(const char *text,const char *zone,uint32_t *address,unsigned *prefix);
/* The logical interfaces on the customer device, or on the management device. */
int zones(char out[ZONES][64]);
int homes(char out[ZONES][64]);
#endif
