#ifndef KAHAF_SPLIT_H
#define KAHAF_SPLIT_H
#include <stdbool.h>
#include <stdint.h>
#include <sys/stat.h>
#include <sys/types.h>

/* Shared start-up rules of the two services that split into a privileged
 * parent without data and a data process without privileges. */
enum { NOBODY=65534 };
/* Drop to one user, and keep either CAP_NET_ADMIN or nothing. */
bool split_drop(uid_t uid,gid_t gid,bool network);
/* A uid of -1 accepts any owner. */
bool split_private(const char *path,uid_t uid,struct stat *st);
/* UTC and boot-time seconds, and whether a time service set the clock. */
bool split_clock(void *unused,int64_t *wall,int64_t *boot,bool *synced);
#endif
