#include "json.h"
#include <stdlib.h>
#include <string.h>

static const char *space(const char *p)
{
    while (*p==' ' || *p=='\t' || *p=='\n' || *p=='\r') p++;
    return p;
}

static int hex(const char *p)
{
    int v=0;
    for (int i=0;i<4;i++) {
        char c=p[i];
        int d=c>='0' && c<='9' ? c-'0' : c>='a' && c<='f' ? c-'a'+10 : c>='A' && c<='F' ? c-'A'+10 : -1;
        if (d<0) return -1;
        v=v*16+d;
    }
    return v;
}

static const char *skip_text(const char *p)
{
    if (*p++!='"') return NULL;
    while (*p!='"') {
        if ((unsigned char)*p<32) return NULL;
        if (*p=='\\') {
            p++;
            if (*p=='u') {
                if (hex(p+1)<0) return NULL;
                p+=4;
            } else if (!*p || !strchr("\"\\/bfnrt",*p)) return NULL;
        }
        p++;
    }
    return p+1;
}

static const char *digits(const char *p)
{
    const char *start=p;
    while (*p>='0' && *p<='9') p++;
    return p==start ? NULL : p;
}

static const char *skip_number(const char *p)
{
    if (*p=='-') p++;
    if (*p=='0' && p[1]>='0' && p[1]<='9') return NULL;
    if (!(p=digits(p))) return NULL;
    if (*p=='.' && !(p=digits(p+1))) return NULL;
    if (*p=='e' || *p=='E') {
        p++;
        if (*p=='+' || *p=='-') p++;
        p=digits(p);
    }
    return p;
}

/* Behind the value, or NULL. */
static const char *skip(const char *p,int depth)
{
    if (*p=='"') return skip_text(p);
    if (*p=='-' || (*p>='0' && *p<='9')) return skip_number(p);
    static const char *const words[]={"true","false","null"};
    for (int i=0;i<3;i++) if (!strncmp(p,words[i],strlen(words[i]))) return p+strlen(words[i]);
    if ((*p!='{' && *p!='[') || !depth) return NULL;
    char close=*p=='{' ? '}' : ']';
    p=space(p+1);
    if (*p==close) return p+1;
    for (;;) {
        if (close=='}') {
            if (!(p=skip_text(p))) return NULL;
            p=space(p);
            if (*p++!=':') return NULL;
            p=space(p);
        }
        if (!(p=skip(p,depth-1))) return NULL;
        p=space(p);
        if (*p==close) return p+1;
        if (*p++!=',') return NULL;
        p=space(p);
    }
}

const char *json_open(const char *text)
{
    text=space(text);
    const char *end=skip(text,JSON_DEPTH);
    return end && !*space(end) ? text : NULL;
}

const char *json_get(const char *v,const char *key)
{
    if (!v || *v!='{') return NULL;
    size_t n=strlen(key);
    for (v=space(v+1);*v=='"';v=space(v+1)) {
        bool found=!strncmp(v+1,key,n) && v[1+n]=='"';
        v=space(space(skip_text(v))+1);
        if (found) return v;
        v=space(skip(v,JSON_DEPTH));
        if (*v!=',') break;
    }
    return NULL;
}

const char *json_item(const char *v,int n)
{
    if (!v || *v!='[' || n<0) return NULL;
    v=space(v+1);
    if (*v==']') return NULL;
    while (n--) {
        v=space(skip(v,JSON_DEPTH));
        if (*v!=',') return NULL;
        v=space(v+1);
    }
    return v;
}

bool json_true(const char *v) { return v && !strncmp(v,"true",4); }

bool json_number(const char *v,int64_t *out)
{
    if (!v) return false;
    bool quoted=*v=='"';
    if (quoted) v++;
    const char *p=v;
    if (*p=='-') p++;
    size_t n=strspn(p,"0123456789");
    if (!n || n>18 || (quoted ? p[n]!='"' : p[n] && strchr(".eE",p[n]))) return false;
    *out=strtoll(v,NULL,10);
    return true;
}

static size_t encode(unsigned c,char out[4])
{
    if (c<0x80) { out[0]=(char)c; return 1; }
    size_t n=c<0x800 ? 2 : c<0x10000 ? 3 : 4;
    for (size_t i=n;--i;c>>=6) out[i]=(char)(0x80|(c&0x3f));
    out[0]=(char)((n==2 ? 0xc0 : n==3 ? 0xe0 : 0xf0)|c);
    return n;
}

bool json_text(const char *v,char *out,size_t size)
{
    if (!size) return false;
    *out=0;
    if (!v || *v!='"') return false;
    size_t used=0;
    for (v++;*v!='"';v++) {
        char part[4]={*v};
        size_t n=1;
        if (*v=='\\') {
            static const char from[]="bfnrt",to[]="\b\f\n\r\t";
            const char *at=strchr(from,*++v);
            part[0]=at ? to[at-from] : *v;
            if (*v=='u') {
                unsigned c=(unsigned)hex(v+1);
                v+=4;
                if (c>=0xd800 && c<0xdc00 && v[1]=='\\' && v[2]=='u') {
                    unsigned low=(unsigned)hex(v+3);
                    if (low>=0xdc00 && low<0xe000) {
                        c=0x10000+((c-0xd800)<<10)+(low-0xdc00);
                        v+=6;
                    }
                }
                /* Half a pair and a zero are no text. */
                if (!c || (c>=0xd800 && c<0xe000)) goto refuse;
                n=encode(c,part);
            }
        }
        if (used+n>=size) goto refuse;
        memcpy(out+used,part,n);
        used+=n;
    }
    out[used]=0;
    return true;
refuse:
    *out=0;
    return false;
}

size_t json_quote(char *out,size_t used,size_t size,const char *text)
{
    static const char h[]="0123456789abcdef";
    if (used+2>=size) return 0;
    out[used++]='"';
    for (;*text;text++) {
        unsigned char c=(unsigned char)*text;
        if (used+8>=size) return 0;
        if (c=='"' || c=='\\') out[used++]='\\';
        if (c<32) {
            memcpy(out+used,"\\u00",4);
            out[used+4]=h[c>>4];
            out[used+5]=h[c&15];
            used+=6;
        } else out[used++]=(char)c;
    }
    out[used++]='"';
    out[used]=0;
    return used;
}
