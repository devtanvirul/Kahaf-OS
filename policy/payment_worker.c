#define _POSIX_C_SOURCE 200809L
#include "payment.h"
#include "collection.h"
#include "report_service.h"
#include "../native/credentials.h"
#include <openssl/crypto.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

/* Separate, opt-in lab executable. Never open the report reader's filename. */
#define FILE_NAME "payments-lab.db"
enum { PREPARE=9, CONFIRM=10 };
typedef struct {
    ReportService service;
    PaymentReview review;
    CollectionWalk walk;
    struct stat file;
    bool disabled;
} Writer;

static bool verified(const Writer *w)
{
    struct stat s;
    return !lstat(FILE_NAME,&s) && S_ISREG(s.st_mode) && s.st_uid==geteuid() &&
        !(s.st_mode&0077) && s.st_nlink==1 && s.st_dev==w->file.st_dev &&
        s.st_ino==w->file.st_ino;
}

static int64_t number(const unsigned char *p)
{
    if (*p&128) return -1;
    int64_t value=0;
    for (int i=0;i<8;i++) value=value*256+p[i];
    return value;
}

static void encode(unsigned char *p,int size,uint64_t value)
{
    while (size) {
        p[--size]=(unsigned char)value;
        value>>=8;
    }
}

static size_t collection(Writer *w,unsigned char *in,size_t n,unsigned char *out,
                         int64_t now,int today)
{
    out[0]=4;
    if (n!=75 && n!=91) return 1;
    Ticket ticket;
    memcpy(&ticket,in+2,sizeof ticket);
    CollectionPage page;
    int rc=collection_read(w->service.billing,&w->service.admin,&ticket,now,today,
        number(in+66),in[74],n==91 ? in+75 : NULL,&w->walk,&page);
    OPENSSL_cleanse(&ticket,sizeof ticket);
    if (rc) {
        out[0]=rc==FORBIDDEN ? 2 : rc>0 ? 4 : 5;
        return 1;
    }
    memset(out,0,184);
    out[1]=(unsigned char)page.count;
    out[2]=page.more;
    if (page.more) memcpy(out+3,w->walk.token,16);
    encode(out+19,8,page.collected);
    encode(out+27,8,page.due);
    encode(out+35,8,page.free_plans);
    encode(out+43,8,page.credit);
    encode(out+51,4,today);
    for (int i=0;i<page.count;i++) {
        const CollectionRow *r=&page.rows[i];
        unsigned char *p=out+55+43*i;
        encode(p,8,r->owner);
        encode(p+8,8,r->revision);
        encode(p+16,8,r->amount);
        encode(p+24,8,r->credit);
        encode(p+32,4,r->day);
        encode(p+36,4,r->end);
        p[40]=(unsigned char)r->months;
        p[41]=(unsigned char)r->operation;
        p[42]=(unsigned char)r->reversed;
    }
    return 184;
}

static size_t dispatch(void *context,unsigned char *in,size_t n,unsigned char *out)
{
    Writer *w=context;
    ReportService *s=&w->service;
    struct timespec now,wall;
    out[0]=5;
    if (w->disabled || !verified(w) || clock_gettime(CLOCK_MONOTONIC,&now) ||
        clock_gettime(CLOCK_REALTIME,&wall) || !report_day(wall.tv_sec)) {
        w->disabled=true;
        payment_clear(&w->review);
        OPENSSL_cleanse(&w->walk,sizeof w->walk);
        OPENSSL_cleanse(&s->admin,sizeof s->admin);
        return 1;
    }
    if (n>=2 && in[0]==1 && in[1]==11)
        return collection(w,in,n,out,now.tv_sec,report_day(wall.tv_sec));
    if (n<2 || in[0]!=1 || (in[1]!=PREPARE && in[1]!=CONFIRM)) {
        size_t size=report_request(s,in,n,out,now.tv_sec,wall.tv_sec);
        if (n>=2 && !out[0] && (in[1]==1 || in[1]==2)) {
            payment_clear(&w->review);
            OPENSSL_cleanse(&w->walk,sizeof w->walk);
        }
        return size;
    }
    out[0]=4;
    if (n!=(in[1]==PREPARE ? 92u : 90u) || number(in+66)<=0) return 1;
    sqlite3_int64 owner=number(in+66);
    int day=report_day(wall.tv_sec);
    Ticket ticket;
    memcpy(&ticket,in+2,sizeof ticket);
    int rc=BAD_INPUT;
    size_t size=1;
    if (in[1]==PREPARE) {
        int64_t revision=number(in+74),amount=number(in+82);
        if (revision>=0 && amount>=0 && in[90]>=PAY && in[90]<=UNDO && in[91]<=PAID_END)
            rc=payment_prepare(&w->review,&s->admin,&ticket,s->billing,now.tv_sec,day,
                               owner,revision,(enum Operation)in[90],amount,(enum Basis)in[91]);
        if (!rc) {
            report_entry(out+1,&w->review.entry);
            memcpy(out+81,w->review.token,PAYMENT_TOKEN);
            size=97;
        }
    } else {
        Entry e;
        bool duplicate=false;
        rc=payment_confirm(&w->review,&s->admin,&ticket,s->billing,now.tv_sec,day,
                           owner,in+74,&e,&duplicate);
        if (!rc) {
            report_entry(out+1,&e);
            out[81]=duplicate;
            size=82;
        }
    }
    OPENSSL_cleanse(&ticket,sizeof ticket);
    if (rc==DB_ERROR) w->disabled=true;
    out[0]=!rc ? 0 : rc==MISSING ? 1 : rc==FORBIDDEN ? 2 : rc>0 ? 4 : 5;
    return size;
}

int main(int argc,char **argv)
{
    if (argc!=4 || strcmp(argv[1],"--isolated-writer") || argv[2][0]!='/' ||
        argv[3][0]!='/' || !geteuid() || !getegid()) return 1;
    umask(0077);
    int dir=state_lock(argv[2]);
    if (dir<0) return 1;
    Writer w={0};
    ReportService *s=&w.service;
    bool ok=load_verifier(&s->verifier) && !lstat(FILE_NAME,&w.file) && verified(&w) &&
        !store_open(FILE_NAME,false,&s->billing) && verified(&w) && !collection_index(s->billing) &&
        service_loop(argv[3],dispatch,&w);
    if (s->billing) sqlite3_close(s->billing);
    OPENSSL_cleanse(&w,sizeof w);
    close(dir);
    return ok ? 0 : 1;
}
