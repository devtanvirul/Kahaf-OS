#ifndef KAHAF_ARCHIVE_H
#define KAHAF_ARCHIVE_H
#include "backups.h"
#include <stddef.h>

/* One passphrase-protected billing backup, version 1, all numbers big-endian.
 * Header, 40 bytes: "KAHAFBK", version 1, ledger size (8), saved time (8),
 * random salt (16). Then the ledger in 4096-byte parts, the last may be short.
 * Each part is AES-256-GCM ciphertext followed by its 16-byte tag. The nonce
 * is the part number and the header is authenticated with every part. The key
 * is scrypt(passphrase, salt, N=32768, r=8, p=3) and needs 32 MB once. */
enum {
    ARCHIVE_HEADER=40, ARCHIVE_PART=4096, ARCHIVE_TAG=16,
    ARCHIVE_SEALED=ARCHIVE_PART+ARCHIVE_TAG, ARCHIVE_LIMIT=16*1024*1024,
    ARCHIVE_PASS_MIN=12, ARCHIVE_PASS_MAX=256
};
enum ArchiveResult { ARCHIVE_MORE, ARCHIVE_SAVED, ARCHIVE_REFUSED };

typedef struct {
    unsigned char key[32],header[ARCHIVE_HEADER];
    uint64_t bytes;
    uint32_t next,count;
    int fd;
    bool open,import;
} Archive;

/* Working directory and locking rules of backups.h apply. One transfer at a
 * time, each part once and in order. Any failure ends the transfer and
 * removes its staging files. Nothing here changes the live store. */
int archive_export(Archive *a,int slot,const unsigned char *pass,size_t size);
/* Seals the next part. Returns its size, or 0 after closing the transfer. */
size_t archive_read(Archive *a,uint32_t part,unsigned char out[ARCHIVE_SEALED]);
int archive_import(Archive *a,const unsigned char header[ARCHIVE_HEADER],bool replace,
                   const unsigned char *pass,size_t size);
int archive_write(Archive *a,uint32_t part,const unsigned char *in,size_t size,
                  sqlite3 *reference,enum ArchiveResult *result);
void archive_close(Archive *a);
#endif
