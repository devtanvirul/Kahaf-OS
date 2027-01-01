#ifndef KAHAF_DRIVE_H
#define KAHAF_DRIVE_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Copies of the whole setup in the owner's Google Drive, and the way back.
 * See docs/DRIVE.md. ROOT is empty on a router. */
#ifndef ROOT
#define ROOT ""
#endif
#ifndef RUN_DIR
#define RUN_DIR "/var/run/kahaf-drive"
#endif
#define KEEP_DIR ROOT "/etc/kahaf-drive"
#define WORK_DIR RUN_DIR "/work"
#define STAGED_DIR RUN_DIR "/staged"
#define SEALED WORK_DIR "/sealed"

/* One file, all numbers big-endian. Header, 64 bytes: "KAHAFOS", version 1,
 * time (8), salt of the passphrase (16), salt of this file (16), size of the
 * content (8), zeros (8). Then the content in parts of 64 KB, each AES-256-GCM
 * with its 16-byte tag, the number of the part as nonce and the header as
 * additional data. The key of a file is HMAC-SHA256 of its header under the
 * owner's key, and that is scrypt(passphrase, salt, N=32768, r=8, p=3). So the
 * router can seal without keeping the passphrase.
 * Content: 512 bytes of text about it, then twice a size (8) and a .tar.gz:
 * the settings, and the records as verified copies. */
enum { SEAL_HEAD=64, SEAL_PART=65536, SEAL_TAG=16, INFO_SIZE=512, SEAL_LIMIT=24*1024*1024,
       PASS_MIN=12, PASS_MAX=256 };
typedef struct { unsigned char salt[16],master[32]; } Seal;
typedef struct {
    int64_t made,customers,bytes;
    char version[32],release[32],board[64];
} Info;

bool seal_passphrase(const char *pass);
/* fresh: with a new salt, else with the one in seal. */
bool seal_derive(Seal *seal,const char *pass,bool fresh);

/* Why something did not work. The names are in main.c. */
enum Trouble { FINE, NO_CLOCK, NO_SPACE, NO_COPY, NO_NET, NO_TRUST, NO_SIGN_IN, NO_SCRIPT, WRONG_KEY, SCRIPT_ERROR, TOO_MANY,
    TOO_LARGE, NO_FILE, WRONG_PASS, DAMAGED, WRONG_ROUTER, NEWER, BUSY, FAILED, TROUBLES };

/* Collects, verifies, packs and seals everything into SEALED. */
enum Trouble pack(const Seal *seal,int64_t made);
/* Opens a file into STAGED_DIR, checks it and that it fits this router. */
enum Trouble unpack(const char *file,const char *pass,Info *info);
/* The file that unpack left. False without one. */
bool staged(Info *info);
void unstage(void);
/* Puts the staged files in place. What was there is kept in BEFORE_DIR, and
 * comes back if this fails. The router has to restart afterwards. */
enum Trouble apply(void);
/* Customers in these records, -1 without them. */
int64_t count_customers(void);
bool write_file(const char *path,const void *data,size_t size);

/* Sends SEALED to the owner's script and returns only when it has confirmed the
 * SHA-256. Runs without any right of its own. */
enum { URL_MOST=320, KEY_SIZE=64 };
bool url_valid(const char *url);
enum Trouble post(const char *url,const char *key,int64_t made);
#endif
