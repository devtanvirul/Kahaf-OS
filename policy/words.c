#define _POSIX_C_SOURCE 200809L
#include "words.h"
#include "payqr.h"
#include "payment_note.h"
#include <errno.h>
#include <string.h>
#include <sys/stat.h>

#define FILE_NAME "words"
static const unsigned char mark[4]={'K','P','W',1};
static const struct { const char *text; short letters; bool hides; } list[W_COUNT]={{"",0,false},
#define WORD(name,letters,hides,group,sample,label,text) {text,letters,hides},
    WORDS(WORD)
#undef WORD
};
_Static_assert(W_COUNT<=256,"a word has a number of one byte");

const char *word_standard(enum Word word)
{
    return word<W_COUNT ? list[word].text : "";
}

/* A link of the web or a phone number. It becomes the address of a button. */
static bool target(const char *s)
{
    if (!strncmp(s,"https://",8)) {
        if (!s[8] || strchr("/?#.",s[8])) return false;
        for (;*s;s++) if (*s<=' ' || *s>'~' || strchr("\"'<>\\`{}|^",*s)) return false;
        return true;
    }
    size_t digits=0;
    if (*s=='+') s++;
    for (;*s;s++,digits++) if (*s<'0' || *s>'9') return false;
    return digits>=8 && digits<=15;
}

static bool valid(int word,const char *s)
{
    if (!*s) return list[word].hides;
    if (word==W_WHATSAPP_TO) return strlen(s)<=300 && target(s);
    if (word==W_WHATSAPP_ON) {
        /* Each page once, in this order. */
        const char *from=WHATSAPP_PAGES;
        for (;*s;s++,from++) if (!(from=strchr(from,*s))) return false;
        return true;
    }
    return s[strspn(s," ")] && panel_text(s,strlen(s)+1,list[word].letters);
}

static void standard(Words *w)
{
    *w=(Words){0};
    for (int i=0;i<W_COUNT;i++) w->text[i]=list[i].text;
}

bool words_decode(const unsigned char *data,size_t size,Words *out)
{
    char *to=out->store;
    int last=0;
    standard(out);
    if (size>WORDS_MAX) return false;
    for (size_t at=0;at<size;) {
        if (size-at<3) goto wrong;
        int word=data[at];
        size_t n=(size_t)data[at+1]<<8|data[at+2];
        at+=3;
        if (word<=last || n>size-at) goto wrong;
        last=word;
        if (word<W_COUNT) {
            if (memchr(data+at,0,n)) goto wrong;
            memcpy(to,data+at,n);
            to[n]=0;
            if (!valid(word,to)) goto wrong;
            out->text[word]=to;
            out->own[word]=true;
            to+=n+1;
        }
        at+=n;
    }
    return true;
wrong:
    standard(out);
    return false;
}

bool words_read(Words *out)
{
    unsigned char data[sizeof mark+WORDS_MAX+1];
    struct stat st;
    standard(out);
    if (lstat(FILE_NAME,&st)) return errno==ENOENT;
    long n=private_read(FILE_NAME,data,sizeof data);
    return n>=(long)sizeof mark && !memcmp(data,mark,sizeof mark) &&
        words_decode(data+sizeof mark,(size_t)n-sizeof mark,out);
}

int words_save(const unsigned char *data,size_t size)
{
    static Words check;
    unsigned char file[sizeof mark+WORDS_MAX];
    if (!words_decode(data,size,&check)) return BAD_INPUT;
    memcpy(file,mark,sizeof mark);
    if (size) memcpy(file+sizeof mark,data,size);
    return private_write(FILE_NAME,"words.new",file,sizeof mark+size) ? OK : DB_ERROR;
}
