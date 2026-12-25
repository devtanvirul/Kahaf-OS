#ifndef KAHAF_PORTS_H
#define KAHAF_PORTS_H
#include "../policy/foreign.h"
#include "../traffic/nft.h"
#include <net/if.h>

/* The ports of the customer bridge, or the customer interface itself when it is no bridge. */
enum { PORTS_MAX=32, PORTS_OWN=8 };
typedef struct { char name[IF_NAMESIZE]; unsigned index; unsigned char via; } Port;
typedef struct {
    size_t count,own;
    Port rows[PORTS_MAX];
    unsigned char address[PORTS_OWN][4],mac[6]; /* of the customer interface */
    bool block;
} Ports;

size_t ports_create(const Ports *p,char *out,size_t size);
/* False if the table is not the one that ports_create made. Adds what its sets hold. */
bool ports_parse(char *listing,const Ports *p,int64_t now,ForeignState *state);
void ports_note(ForeignState *state,const ForeignRow *row);
#define PORTS_TABLE "netdev kahaf_ports"
#endif
