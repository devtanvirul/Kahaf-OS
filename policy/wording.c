#define _POSIX_C_SOURCE 200809L
#include "wording.h"
#include "samples.h"
#include "guard.h"
#include <openssl/crypto.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* The same number as in the worker: the disk is full or fails. */
enum { STATUS_STORAGE=7 };

static const struct { unsigned char group,sample,hides; short letters; const char *label; } about[]={
#define WORD(name,letters,hides,group,sample,label,text) {group,sample,hides,letters,label},
    WORDS(WORD)
#undef WORD
};

static void field(FILE *f,const char *s)
{
    size_t n=strlen(s);
    fputc((int)(n>>8),f);
    fputc((int)(n&255),f);
    fputs(s,f);
}

static bool list(FILE *f)
{
    static Words own;
    (void)words_read(&own); /* a file that cannot be used shows as empty and is replaced by the next save */
    fputc(W_COUNT-1,f);
    for (int i=1;i<W_COUNT;i++) {
        fputc(about[i-1].group,f);
        fputc(about[i-1].sample,f);
        fputc(about[i-1].hides|own.own[i]<<1,f);
        fputc(about[i-1].letters>>8,f);
        fputc(about[i-1].letters&255,f);
        field(f,about[i-1].label);
        field(f,word_standard((enum Word)i));
        field(f,own.own[i] ? own.text[i] : "");
    }
    return true;
}

static bool sample(FILE *f,sqlite3 *db,int which,int64_t time,int today)
{
    static Words marks;
    PortalSettings settings;
    PortalPrefs prefs;
    PayQr qr;
    char scratch[PORTAL_MAX+1];
    if (portal_settings_read(db,&settings) || !portal_decode(settings.data,scratch,&prefs)) return false;
    (void)payqr_read(&qr);
    prefs.qr=&qr;
    sample_marks(&prefs,&marks);
    /* One time for the whole day, so all parts are of the same page. */
    return !portal_sample(f,(enum Sample)(which&127),&prefs,today,time-time%86400,which>127);
}

static size_t reply(const char *body,size_t size,size_t offset,unsigned char *out)
{
    if (!size || size>65535) { out[0]=5; return 1; }
    if (offset>=size) return 1;
    uint32_t mark=2166136261U;
    for (size_t i=0;i<size;i++) mark=(mark^(unsigned char)body[i])*16777619U;
    memset(out,0,WORDING_REPLY);
    out[1]=(unsigned char)(size>>8);
    out[2]=(unsigned char)size;
    for (int i=0;i<4;i++) out[3+i]=(unsigned char)(mark>>(24-8*i));
    memcpy(out+7,body+offset,size-offset<WORDING_PART ? size-offset : WORDING_PART);
    return WORDING_REPLY;
}

static size_t save(WordsDraft *d,const unsigned char *in,size_t size,unsigned char *out,int64_t now,bool room)
{
    size_t offset=(size_t)in[0]<<8|in[1],part=size-3;
    if (!offset) { d->used=0; d->started=now; }
    if (offset!=d->used || part>sizeof d->data-d->used || now<d->started || now-d->started>=120) {
        d->used=0;
        return 1;
    }
    memcpy(d->data+offset,in+3,part);
    d->used+=part;
    if (in[2]) {
        static Words check;
        size_t all=d->used;
        d->used=0;
        if (!words_decode(d->data,all,&check)) return 1;
        int guard=room ? store_guard(3000) : -1;
        int rc=guard<0 ? DB_ERROR : words_save(d->data,all);
        if (guard>=0) close(guard);
        if (rc) { out[0]=STATUS_STORAGE; return 1; }
    }
    out[0]=0;
    out[1]=1;
    return 2;
}

size_t wording_request(WordsDraft *draft,Admin *admin,sqlite3 *db,const unsigned char *in,size_t n,unsigned char *out,
                       int64_t now,int64_t time,int today,bool room)
{
    out[0]=4;
    if (n<66) return 1;
    size_t size=n-66;
    Ticket t;
    memcpy(&t,in+2,sizeof t);
    bool allowed=admin_authorized(admin,&t,now);
    OPENSSL_cleanse(&t,sizeof t);
    if (!allowed) { out[0]=2; return 1; }
    const unsigned char op=in[1];
    in+=66;
    if (op==WORDS_SAVE) return size<3 || size>3+WORDS_PART || in[2]>1 ? 1 : save(draft,in,size,out,now,room);
    if (op==WORDS_READ ? size!=2 : op!=WORDS_PAGE || size!=3 || (*in&127)>=S_COUNT) return 1;
    char *body=NULL;
    size_t bytes=0;
    FILE *f=open_memstream(&body,&bytes);
    bool ok=f && (op==WORDS_READ ? list(f) : sample(f,db,*in,time,today));
    if (f && fclose(f)) ok=false;
    const char *from=body,*main=ok && op==WORDS_PAGE ? strstr(body,"<main") : NULL;
    if (main) { bytes-=(size_t)(main-body); from=main; }
    out[0]=ok ? 4 : 5;
    n=ok ? reply(from,bytes,(size_t)in[size-2]<<8|in[size-1],out) : 1;
    free(body);
    return n;
}
