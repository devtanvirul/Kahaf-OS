#ifndef KAHAF_OPEN_H
#define KAHAF_OPEN_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/stat.h>
#include "gate.h"
#include "../policy/payqr.h"

/* The names that stay reachable after a plan has ended, and their addresses. The
 * unprivileged process asks the name server of this router for them, the same
 * one that the phones ask, so both get the same answers. */
enum { OPEN_NAMES=32, OPEN_ASK=20, OPEN_KEEP=3600 };
typedef struct {
    int fd;
    struct stat file;
    bool read,told;          /* told: the other process has these addresses */
    unsigned pace;           /* 0: nothing stays open */
    size_t names,count;
    char name[OPEN_NAMES][254];
    uint16_t id[OPEN_NAMES];
    unsigned char to[OPEN_MAX][4];
    int64_t seen[OPEN_MAX],next;
} Opening;

/* Follows the settings in the current directory, the state directory. */
void opening_read(Opening *o);
/* Asks and listens without waiting. now is in seconds, wanted says if there is
 * a device for it. True when the other process has to be told. */
bool opening_step(Opening *o,int64_t now,bool wanted);
/* The question for a name, or 0. */
size_t opening_question(const char *name,uint16_t id,unsigned char out[512]);
/* Takes the public IPv4 addresses out of the answer to one of our questions. */
void opening_answer(Opening *o,const unsigned char *data,size_t size,int64_t now);
#endif
