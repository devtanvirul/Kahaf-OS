#define _GNU_SOURCE
#include "archive.h"
#include "../backend/snapshot.h"
#include <errno.h>
#include <fcntl.h>
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static const unsigned char magic[8]={'K','A','H','A','F','B','K',1};

static void put64(unsigned char *p,uint64_t v)
{
    for (int i=7;i>=0;i--,v>>=8) p[i]=(unsigned char)v;
}

static uint64_t get64(const unsigned char *p)
{
    uint64_t v=0;
    for (int i=0;i<8;i++) v=v<<8|p[i];
    return v;
}

void archive_close(Archive *a)
{
    if (a->open) {
        if (a->fd>=0) close(a->fd);
        if (a->import) backup_unstage();
    }
    OPENSSL_cleanse(a,sizeof *a);
}

/* Count characters, not bytes, so the minimum also holds for Bengali. */
static bool passphrase(const unsigned char *pass,size_t size)
{
    if (size>ARCHIVE_PASS_MAX || memchr(pass,0,size)) return false;
    size_t characters=0;
    for (size_t i=0;i<size;i++) characters+=(pass[i]&0xc0)!=0x80;
    return characters>=ARCHIVE_PASS_MIN;
}

static bool sizes(Archive *a)
{
    a->bytes=get64(a->header+8);
    a->count=(uint32_t)((a->bytes+ARCHIVE_PART-1)/ARCHIVE_PART);
    uint64_t saved=get64(a->header+16);
    return a->bytes>=512 && a->bytes<=ARCHIVE_LIMIT && !(a->bytes%512) &&
        saved && saved<=INT64_C(253402300799);
}

static bool derive(Archive *a,const unsigned char *pass,size_t size)
{
    return EVP_PBE_scrypt((const char *)pass,size,a->header+24,16,
        32768,8,3,UINT64_C(48)*1024*1024,a->key,sizeof a->key)==1;
}

static size_t length(const Archive *a)
{
    uint64_t rest=a->bytes-(uint64_t)a->next*ARCHIVE_PART;
    return rest>ARCHIVE_PART ? ARCHIVE_PART : (size_t)rest;
}

/* The key belongs to one file, so the part number is a unique nonce. A part
 * from another position, file or header fails authentication. */
static bool crypt_part(const Archive *a,bool seal,const unsigned char *in,size_t n,unsigned char *out)
{
    unsigned char nonce[12]={0},tag[ARCHIVE_TAG];
    put64(nonce+4,a->next);
    EVP_CIPHER_CTX *c=EVP_CIPHER_CTX_new();
    int used=0,tail=0;
    if (!seal) memcpy(tag,in+n,sizeof tag);
    bool ok=c && EVP_CipherInit_ex(c,EVP_aes_256_gcm(),NULL,a->key,nonce,seal)==1 &&
        EVP_CipherUpdate(c,NULL,&used,a->header,ARCHIVE_HEADER)==1 &&
        EVP_CipherUpdate(c,out,&used,in,(int)n)==1 && used==(int)n &&
        (seal || EVP_CIPHER_CTX_ctrl(c,EVP_CTRL_GCM_SET_TAG,ARCHIVE_TAG,tag)==1) &&
        EVP_CipherFinal_ex(c,out+used,&tail)==1 && !tail &&
        (!seal || EVP_CIPHER_CTX_ctrl(c,EVP_CTRL_GCM_GET_TAG,ARCHIVE_TAG,out+n)==1);
    EVP_CIPHER_CTX_free(c);
    if (!ok) OPENSSL_cleanse(out,n);
    return ok;
}

static bool read_all(int fd,unsigned char *p,size_t n,off_t at)
{
    while (n) {
        ssize_t got=pread(fd,p,n,at);
        if (got<0 && errno==EINTR) continue;
        if (got<=0) return false;
        p+=got;
        at+=got;
        n-=(size_t)got;
    }
    return true;
}

static bool write_all(int fd,const unsigned char *p,size_t n)
{
    while (n) {
        ssize_t put=write(fd,p,n);
        if (put<0 && errno==EINTR) continue;
        if (put<=0) return false;
        p+=put;
        n-=(size_t)put;
    }
    return true;
}

int archive_export(Archive *a,int slot,const unsigned char *pass,size_t size)
{
    char path[64];
    struct stat st;
    if (a->open || !passphrase(pass,size)) return BAD_INPUT;
    if (!backup_path(slot,path)) return MISSING;
    /* A damaged copy must not leave the router as if it were usable. */
    if (backup_check(slot)) return BAD_INPUT;
    int fd=open(path,O_RDONLY|O_NOFOLLOW|O_CLOEXEC);
    if (fd<0) return DB_ERROR;
    *a=(Archive){.fd=fd,.open=true};
    memcpy(a->header,magic,sizeof magic);
    bool ok=!fstat(fd,&st) && st.st_size>0 && st.st_mtime>0;
    if (ok) {
        put64(a->header+8,(uint64_t)st.st_size);
        put64(a->header+16,(uint64_t)st.st_mtime);
    }
    if (ok && sizes(a) && RAND_bytes(a->header+24,16)==1 && derive(a,pass,size)) return OK;
    archive_close(a);
    return DB_ERROR;
}

size_t archive_read(Archive *a,uint32_t part,unsigned char out[ARCHIVE_SEALED])
{
    unsigned char plain[ARCHIVE_PART]={0};
    size_t n=0;
    if (a->open && !a->import && part==a->next && part<a->count) {
        n=length(a);
        if (!read_all(a->fd,plain,n,(off_t)part*ARCHIVE_PART) ||
            !crypt_part(a,true,plain,n,out)) n=0;
        OPENSSL_cleanse(plain,sizeof plain);
    }
    if (!n || ++a->next==a->count) archive_close(a);
    return n ? n+ARCHIVE_TAG : 0;
}

int archive_import(Archive *a,const unsigned char header[ARCHIVE_HEADER],bool replace,
                   const unsigned char *pass,size_t size)
{
    if (a->open || !passphrase(pass,size) || memcmp(header,magic,sizeof magic)) return BAD_INPUT;
    Archive next={.fd=-1,.import=true};
    memcpy(next.header,header,ARCHIVE_HEADER);
    int rc=sizes(&next) ? OK : BAD_INPUT;
    if (!rc) rc=backup_stage(next.bytes,replace,&next.fd);
    if (!rc) {
        next.open=true;
        if (derive(&next,pass,size)) *a=next;
        else {
            archive_close(&next);
            rc=DB_ERROR;
        }
    }
    OPENSSL_cleanse(&next,sizeof next);
    return rc;
}

int archive_write(Archive *a,uint32_t part,const unsigned char *in,size_t size,
                  sqlite3 *reference,enum ArchiveResult *result)
{
    unsigned char plain[ARCHIVE_PART];
    int rc=BAD_INPUT;
    *result=ARCHIVE_MORE;
    if (a->open && a->import && part==a->next && part<a->count && size==length(a)+ARCHIVE_TAG &&
        crypt_part(a,false,in,size-ARCHIVE_TAG,plain))
        rc=write_all(a->fd,plain,size-ARCHIVE_TAG) ? OK : DB_ERROR;
    OPENSSL_cleanse(plain,sizeof plain);
    if (!rc && ++a->next<a->count) return OK;
    if (!rc) {
        /* Every byte is authenticated now. Only then may SQLite read it. */
        rc=fsync(a->fd) ? DB_ERROR : OK;
        if (close(a->fd)) rc=DB_ERROR;
        a->fd=-1;
        if (!rc) {
            rc=backup_accept(reference,(int64_t)get64(a->header+16));
            *result=rc ? ARCHIVE_REFUSED : ARCHIVE_SAVED;
            if (rc==BAD_INPUT) rc=OK;
        }
    }
    archive_close(a);
    return rc;
}
