#define _POSIX_C_SOURCE 200809L
#include "payqr.h"
#include "../backend/storage.h"
#include "payment_note.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define FILE_NAME "payqr"
static const unsigned char mark[4]={'K','Q','R',1};

bool private_write(const char *name,const char *draft,const unsigned char *data,size_t size)
{
    if (unlink(draft) && errno!=ENOENT) return false;
    int fd=open(draft,O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW|O_CLOEXEC,0600);
    if (fd<0) return false;
    size_t done=0;
    while (done<size) {
        ssize_t n=write(fd,data+done,size-done);
        if (n<0 && errno==EINTR) continue;
        if (n<=0) break;
        done+=(size_t)n;
    }
    bool ok=done==size && !fsync(fd);
    if (close(fd)) ok=false;
    if (ok && !rename(draft,name)) {
        int dir=open(".",O_RDONLY|O_DIRECTORY|O_CLOEXEC);
        if (dir>=0) { (void)fsync(dir); close(dir); }
        return true;
    }
    (void)unlink(draft);
    return false;
}

long private_read(const char *name,unsigned char *data,size_t size)
{
    int fd=open(name,O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC);
    struct stat st;
    size_t used=0;
    if (fd<0) return -1;
    bool ok=!fstat(fd,&st) && S_ISREG(st.st_mode) && st.st_uid==geteuid() && !(st.st_mode&0077) &&
        st.st_nlink==1 && st.st_size>=0 && (uint64_t)st.st_size<=size;
    while (ok && used<(size_t)st.st_size) {
        ssize_t n=read(fd,data+used,(size_t)st.st_size-used);
        if (n<0 && errno==EINTR) continue;
        if (n<=0) ok=false;
        else used+=(size_t)n;
    }
    close(fd);
    return ok ? (long)used : -1;
}

/* Names of hosts only, so that a line can never become a rule or an address. */
static bool hosts_valid(const char *s)
{
    int count=0;
    while (*s) {
        size_t n=strcspn(s,"\n");
        bool letter=false;
        if (n<4 || n>253 || ++count>PAYQR_NAMES || !memchr(s,'.',n)) return false;
        for (size_t i=0,part=0;i<n;i++) {
            char c=s[i];
            if (c=='.') {
                if (!part || s[i-1]=='-') return false;
                part=0;
                letter=false;
                continue;
            }
            if (!((c>='a' && c<='z') || (c>='0' && c<='9') || (c=='-' && part)) || ++part>63) return false;
            letter|=c>='a' && c<='z';
        }
        if (s[n-1]=='.' || s[n-1]=='-' || !letter) return false;
        s+=n;
        if (*s && !*++s) return false;
    }
    return true;
}

static bool valid(const PayQr *q)
{
    size_t used=((size_t)q->side*q->side+7)/8;
    if (q->shown>7 || q->open>15 || (q->pace!=64 && q->pace!=128 && q->pace!=256 && q->pace!=512) ||
        (q->side && (q->side<21 || q->side>PAYQR_SIDE || (q->side-17)%4)) || (!q->side && q->shown&QR_ON) ||
        (*q->name && !panel_text(q->name,sizeof q->name,40)) || !hosts_valid(q->hosts)) return false;
    for (size_t i=used;i<sizeof q->bits;i++) if (q->bits[i]) return false;
    unsigned rest=(unsigned)q->side*q->side%8;
    return !rest || !(q->bits[used-1]&(0xffu>>rest));
}

/* Text fields are padded with zeros and hold none inside. */
static bool words(char *out,const unsigned char *in,size_t size)
{
    size_t n=0;
    while (n<size && in[n]) n++;
    for (size_t i=n;i<size;i++) if (in[i]) return false;
    memcpy(out,in,n);
    out[n]=0;
    return true;
}

bool payqr_decode(const unsigned char in[PAYQR_BYTES],PayQr *out)
{
    PayQr q={.shown=in[0],.open=in[1],.pace=(uint16_t)(in[2]<<8|in[3]),.side=in[4]};
    in+=5;
    memcpy(q.bits,in+PAYQR_NAME,PAYQR_BITS);
    if (!words(q.name,in,PAYQR_NAME) || !words(q.hosts,in+PAYQR_NAME+PAYQR_BITS,PAYQR_HOSTS) || !valid(&q)) return false;
    *out=q;
    return true;
}

void payqr_encode(const PayQr *q,unsigned char out[PAYQR_BYTES])
{
    memset(out,0,PAYQR_BYTES);
    out[0]=q->shown;
    out[1]=q->open;
    out[2]=(unsigned char)(q->pace>>8);
    out[3]=(unsigned char)q->pace;
    out[4]=q->side;
    out+=5;
    memcpy(out,q->name,strlen(q->name));
    memcpy(out+PAYQR_NAME,q->bits,PAYQR_BITS);
    memcpy(out+PAYQR_NAME+PAYQR_BITS,q->hosts,strlen(q->hosts));
}

bool payqr_read(PayQr *out)
{
    unsigned char data[sizeof mark+PAYQR_BYTES+1];
    struct stat st;
    *out=(PayQr){.pace=128};
    if (lstat(FILE_NAME,&st)) return errno==ENOENT;
    return private_read(FILE_NAME,data,sizeof data)==(long)sizeof data-1 && !memcmp(data,mark,sizeof mark) &&
        payqr_decode(data+sizeof mark,out);
}

int payqr_save(const PayQr *q)
{
    unsigned char data[sizeof mark+PAYQR_BYTES];
    if (!valid(q)) return BAD_INPUT;
    memcpy(data,mark,sizeof mark);
    payqr_encode(q,data+sizeof mark);
    return private_write(FILE_NAME,"payqr.new",data,sizeof data) ? OK : DB_ERROR;
}
