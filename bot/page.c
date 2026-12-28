#define _GNU_SOURCE
#include "page.h"
#include "json.h"
#include <ctype.h>
#include <inttypes.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char text[8000],keys[12000],whole[30000];
static size_t text_used,keys_used;
static int in_row,rows;
static bool broken;

void page_new(void)
{
    *text=*keys=0;
    text_used=keys_used=0;
    in_row=rows=0;
    broken=false;
}

static void add(const char *format,va_list args)
{
    int n=vsnprintf(text+text_used,sizeof text-text_used,format,args);
    if (n<0 || (size_t)n>=sizeof text-text_used) broken=true;
    else text_used+=(size_t)n;
}

void say(const char *format,...)
{
    va_list args;
    va_start(args,format);
    add(format,args);
    va_end(args);
}

void line(const char *label,const char *format,...)
{
    va_list args;
    say("%s: <b>",label);
    va_start(args,format);
    add(format,args);
    va_end(args);
    say("</b>\n");
}

static void put(const char *s)
{
    size_t n=strlen(s);
    if (n>=sizeof keys-keys_used) { broken=true; return; }
    memcpy(keys+keys_used,s,n+1);
    keys_used+=n;
}

static void quoted(const char *s)
{
    size_t n=json_quote(keys,keys_used,sizeof keys,s);
    if (n) keys_used=n;
    else broken=true;
}

void row(void) { in_row=0; }

void key(enum Look look,const char *label,const char *format,...)
{
    static const char *const styles[]={"",",\"style\":\"primary\"",",\"style\":\"success\"",",\"style\":\"danger\""};
    char data[80];
    va_list args;
    va_start(args,format);
    int n=vsnprintf(data,sizeof data,format,args);
    va_end(args);
    if (n<1 || n>64) { broken=true; return; }
    /* The last row is closed in page_json. */
    put(in_row ? "," : rows ? "],[" : "[");
    if (!in_row++) rows++;
    put("{\"text\":");
    quoted(shown(label));
    put(",\"callback_data\":");
    quoted(data);
    put(styles[look]);
    put("}");
}

const char *page_json(void)
{
    while (text_used && text[text_used-1]=='\n') text[--text_used]=0;
    size_t n=(size_t)snprintf(whole,sizeof whole,"\"parse_mode\":\"HTML\",\"link_preview_options\":{\"is_disabled\":true},\"reply_markup\":{\"inline_keyboard\":[%s%s]},\"text\":",keys,rows ? "]" : "");
    return broken || n>=sizeof whole || !json_quote(whole,n,sizeof whole,text) ? NULL : whole;
}

static char *spare(void)
{
    static char ring[16][1024];
    static unsigned at;
    char *s=ring[at++%16];
    *s=0;
    return s;
}

/* Bytes of a whole sign, 0 for a broken one. */
static size_t sign(const char *s)
{
    const unsigned char *p=(const unsigned char *)s;
    size_t n=*p<0x80 ? 1 : *p>=0xc2 && *p<0xe0 ? 2 : (*p&0xf0)==0xe0 ? 3 : *p>=0xf0 && *p<0xf5 ? 4 : 0;
    for (size_t i=1;i<n;i++) if ((p[i]&0xc0)!=0x80) return 0;
    if ((*p==0xe0 && p[1]<0xa0) || (*p==0xed && p[1]>0x9f) || (*p==0xf0 && p[1]<0x90) || (*p==0xf4 && p[1]>0x8f)) return 0;
    return n;
}

static const char *clean(const char *s,bool marks)
{
    char *out=spare();
    size_t used=0;
    while (*s && used+8<1024) {
        const char *as=NULL;
        size_t n=sign(s);
        if (!n || (unsigned char)*s<32) { as="?"; n=1; }
        else if (marks && *s=='<') as="&lt;";
        else if (marks && *s=='>') as="&gt;";
        else if (marks && *s=='&') as="&amp;";
        size_t m=as ? strlen(as) : n;
        memcpy(out+used,as ? as : s,m);
        used+=m;
        s+=n;
    }
    out[used]=0;
    return out;
}

const char *html(const char *s) { return clean(s,true); }
const char *shown(const char *s) { return clean(s,false); }

const char *mix(const char *format,...)
{
    char *s=spare();
    va_list args;
    va_start(args,format);
    vsnprintf(s,1024,format,args);
    va_end(args);
    return s;
}

const char *taka(int64_t amount)
{
    char digits[24],*s=spare();
    int n=snprintf(digits,sizeof digits,"%" PRId64,amount<0 ? 0 : amount);
    size_t used=(size_t)sprintf(s,"৳");
    for (int i=0;i<n;i++) {
        if (i && !((n-i)%3)) s[used++]=',';
        s[used++]=digits[i];
    }
    s[used]=0;
    return s;
}

const char *date(int64_t day) { return mix("%02d/%02d/%04d",(int)(day%100),(int)(day/100%100),(int)(day/10000)); }
const char *khid(int64_t id) { return mix("KH-%03" PRId64,id); }

const char *mac_text(const char *m)
{
    return strlen(m)==12 ? mix("%.2s:%.2s:%.2s:%.2s:%.2s:%.2s",m,m+2,m+4,m+6,m+8,m+10) : "?";
}

const char *bytes_text(int64_t n)
{
    int64_t part=n<999995000000 ? 10000000 : 10000000000,h=n/part+(n%part>=part/2);
    if (n>0 && !h) return "less than 0.01 GB";
    return mix("%" PRId64 ".%02d %s",h/100,(int)(h%100),part==10000000 ? "GB" : "TB");
}

void typed(char *out,size_t size,const char *s)
{
    size_t used=0;
    bool gap=false;
    while (*s) {
        size_t n=sign(s);
        const unsigned char *p=(const unsigned char *)s;
        char one=0;
        if (!n) { s++; continue; }
        if (n==1 && (*p<=32 || *p==127)) one=' ';
        /* No-break spaces, and the digits ০ to ৯. */
        else if ((n==2 && p[0]==0xc2 && p[1]==0xa0) || (n==3 && p[0]==0xe2 && p[1]==0x80 && p[2]==0xaf)) one=' ';
        else if (n==3 && p[0]==0xe0 && p[1]==0xa7 && p[2]>=0xa6 && p[2]<=0xaf) one=(char)('0'+p[2]-0xa6);
        if (one==' ') gap=used>0;
        else {
            size_t m=one ? 1 : n;
            if (used+gap+m>=size) break;
            if (gap) out[used++]=' ';
            gap=false;
            memcpy(out+used,one ? &one : s,m);
            used+=m;
        }
        s+=n;
    }
    out[used]=0;
}

bool read_whole(const char *s,int64_t most,int64_t *out)
{
    char digits[20];
    size_t n=0;
    if (!strncmp(s,"৳",strlen("৳"))) s+=strlen("৳");
    while (*s==' ') s++;
    if (!isdigit((unsigned char)*s)) return false;
    for (;*s;s++) {
        /* 1,000 and 1,00,000 */
        if (*s==',' && isdigit((unsigned char)s[1]) && isdigit((unsigned char)s[2])) continue;
        if (!isdigit((unsigned char)*s) || n==sizeof digits-2) return false;
        digits[n++]=*s;
    }
    digits[n]=0;
    if (n>1 && *digits=='0') return false;
    *out=strtoll(digits,NULL,10);
    return *out<=most;
}

bool read_mac(const char *s,char out[13])
{
    size_t n=0;
    for (;*s;s++) {
        if (*s==':' || *s=='-' || *s==' ' || *s=='.') continue;
        if (!isxdigit((unsigned char)*s) || n==12) return false;
        out[n++]=(char)toupper((unsigned char)*s);
    }
    out[n]=0;
    return n==12;
}

int64_t read_khid(const char *s,bool bare)
{
    int64_t id;
    if (*s=='#') s++;
    else if ((*s=='k' || *s=='K') && (s[1]=='h' || s[1]=='H')) s+=2;
    else if (!bare) return 0;
    s+=strspn(s,"- ");
    s+=strspn(s,"0");
    return read_whole(s,INT64_MAX-1,&id) ? id : 0;
}

/* Days since 0000-03-01, as in backend/billing.c. */
static int ordinal(int d)
{
    int y=d/10000,m=d/100%100;
    y-=m<3;
    m+=m<3 ? 9 : -3;
    return 365*y+y/4-y/100+y/400+(153*m+2)/5+d%100-1;
}

static int calendar(int n)
{
    int y=(int)((10000LL*n+14780)/3652425),d=n-(365*y+y/4-y/100+y/400);
    if (d<0) { y--; d=n-(365*y+y/4-y/100+y/400); }
    int m=(100*d+52)/3060;
    return (y+(m+2)/12)*10000+((m+2)%12+1)*100+d-(m*306+5)/10+1;
}

int day_shift(int day,int by) { return calendar(ordinal(day)+by); }
int day_between(int from,int to) { return ordinal(to)-ordinal(from); }

static int month_length(int y,int m)
{
    static const int most[]={31,28,31,30,31,30,31,31,30,31,30,31};
    return most[m-1]+(m==2 && (!(y%4) && (y%100 || !(y%400))));
}

int month_shift(int day,int months,int anchor)
{
    int n=day/10000*12+day/100%100-1+months,y=n/12,m=n%12+1,last=month_length(y,m);
    return y*10000+m*100+(anchor<last ? anchor : last);
}

static int build(int d,int m,int y)
{
    return y>=2000 && y<2200 && m>=1 && m<=12 && d>=1 && d<=month_length(y,m) ? y*10000+m*100+d : 0;
}

bool read_date(const char *s,int today,int *out)
{
    int v[3]={0},n=0,first=0;
    for (;;) {
        size_t k=strspn(s,"0123456789");
        if (!k || k>4) return false;
        if (!n) first=(int)k;
        v[n++]=atoi(s);
        s+=k;
        if (!*s) break;
        if (n==3 || !strchr("/-. ",*s)) return false;
        s++;
    }
    if (n==3) *out=first==4 ? build(v[2],v[1],v[0]) : build(v[0],v[1],v[2]<100 ? 2000+v[2] : v[2]);
    else if (n==2) {
        *out=0;
        for (int y=today/10000-1;y<=today/10000+1;y++) {
            int one=build(v[0],v[1],y);
            if (one && (!*out || abs(day_between(today,one))<abs(day_between(today,*out)))) *out=one;
        }
    } else return false;
    return *out!=0;
}

size_t letters(const char *s)
{
    size_t n=0;
    for (;*s;s++) n+=((unsigned char)*s&0xc0)!=0x80;
    return n;
}
