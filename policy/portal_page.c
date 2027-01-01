#include "portal_settings.h"
#include "payment_note.h"
#include <inttypes.h>
#include <string.h>
#include <time.h>

#define WAVES "<path d='M2 8.8a15 15 0 0 1 20 0M5 12.9a10 10 0 0 1 14 0M8.5 16.4a5 5 0 0 1 7 0M12 20h.01'/>"
#define SIGN(shape) "<svg class=state viewBox='0 0 24 24' aria-hidden=true>" shape "</svg>"
#define CLOCK "<path d='M22 12a10 10 0 1 1-20 0 10 10 0 1 1 20 0M12 6v6l4 2'/>"
#define LOCK "<path d='M4 11h16v10H4zM7 11V8a5 5 0 0 1 10 0v3'/>"
#define OKAY "<path d='M4 12.500l5 5L20 6.500'/>"
#define STOP "<path d='M21 12a9 9 0 1 1-18 0 9 9 0 1 1 18 0M5.600 5.600l12.800 12.800'/>"
#define WALLET "<svg viewBox='0 0 24 24' aria-hidden=true><path d='M20 8V5H5a3 3 0 0 0-3 3v10a2 2 0 0 0 2 2h16V9H5M22 12h-7v5h7z'/></svg>"
/* The colour of the state in the corner. */
#define GOOD ":root{--s:#0a7650;--t:#e7f6ee}@media(prefers-color-scheme:dark){:root{--s:#5bd3a0;--t:#11291f}}"
#define WARN ":root{--s:#8f5607;--t:#fdf4e2}@media(prefers-color-scheme:dark){:root{--s:#e9b565;--t:#2a2213}}"
#define BAD ":root{--s:#bd2b3e;--t:#fdeef0}@media(prefers-color-scheme:dark){:root{--s:#ff8e99;--t:#341b20}}"
/* A hairline between two parts of the card. */
#define CUT "<hr>"
#define PHONE "<svg viewBox='0 0 24 24' aria-hidden=true><path d='M8 3H4a1 1 0 0 0-1 1c0 9.4 7.6 17 17 17a1 1 0 0 0 1-1v-4l-5-2-2 2.5" \
    "A14 14 0 0 1 7.500 10L10 8z'/></svg>"

#define QR "<svg viewBox='0 0 24 24' aria-hidden=true><path d='M4 4h6v6H4zM14 4h6v6h-6zM4 14h6v6H4zM14 14h2v2h-2zM18 14h2M14 18v2M18 18h2v2h-2z'/></svg>"
#define TICK "<svg viewBox='0 0 24 24' aria-hidden=true><path d='M4 12.500l5 5L20 6.500'/></svg>"
#define CHAT "<svg viewBox='0 0 24 24' aria-hidden=true><path d='M4 20l1.200-4A8 8 0 1 1 8 18.800z'/></svg>"
#define GIFT "<svg viewBox='0 0 24 24' aria-hidden=true><path d='M3 9h18v4H3zM5 13v8h14v-8M12 9v12M12 9C8 9 6.500 7.500 7 5.500S11 4 12 9" \
    "c1-5 4.500-5.500 5-3.500S16 9 12 9'/></svg>"

static bool valid(const char *s,int limit)
{
    return s && *s && panel_text(s,strlen(s)+1,limit);
}

static bool dial(const char *input,char out[17])
{
    const unsigned char *s=(const unsigned char *)input;
    int i=0,digits=0;
    while (*s) {
        if (*s=='+' && !i) out[i++]='+';
        else if (strchr(" ().-",*s)) { s++; continue; }
        else {
            if (++digits>15) return false;
            if (*s>='0' && *s<='9') out[i++]=(char)*s;
            else if (s[0]==0xe0 && s[1]==0xa7 && s[2]>=0xa6 && s[2]<=0xaf) {
                out[i++]=(char)('0'+s[2]-0xa6);
                s+=2;
            } else return false;
        }
        s++;
    }
    out[i]=0;
    return digits>=5;
}

static bool message(const char *s,int limit,bool multiline)
{
    if (!s || !*s || !s[strspn(s," \n")]) return false;
    size_t n=strlen(s);
    char flat[1951];
    if (n>=sizeof flat) return false;
    for (size_t i=0;i<=n;i++) flat[i]=multiline && s[i]=='\n' ? ' ' : s[i];
    return panel_text(flat,n+1,limit);
}

bool portal_valid(const PortalPrefs *p)
{
    char phone[17];
    return p && message(p->brand,30,false) && p->support &&
        (!*p->support || (valid(p->support,24) && dial(p->support,phone))) &&
        p->contact && (!*p->contact || message(p->contact,180,true)) &&
        message(p->grace_title,90,false) && message(p->expired_title,90,false) &&
        message(p->grace_message,650,true) && message(p->expired_message,650,true) &&
        message(p->start_title,90,false) && message(p->start_message,650,true) &&
        p->seconds>=CLOSE_LEAST && p->seconds<=CLOSE_MOST;
}

static void escape(FILE *f,char c)
{
    if (c=='&') fputs("&amp;",f);
    else if (c=='<') fputs("&lt;",f);
    else if (c=='>') fputs("&gt;",f);
    else if (c=='"') fputs("&quot;",f);
    else if (c=='\'') fputs("&#39;",f);
    else fputc((unsigned char)c,f);
}

static void text(FILE *f,const char *s)
{
    while (*s) escape(f,*s++);
}

static void bengali(FILE *f,int n)
{
    char digits[12];
    snprintf(digits,sizeof digits,"%d",n);
    for (const char *s=digits;*s;s++) fprintf(f,"\xe0\xa7%c",0xa6+*s-'0');
}

static void numeral(char out[40],int n)
{
    char digits[12];
    snprintf(digits,sizeof digits,"%d",n);
    for (const char *s=digits;*s;s++) out+=snprintf(out,4,"\xe0\xa7%c",0xa6+*s-'0');
    *out=0;
}

/* A word of the owner or the standard one. Empty if it is hidden. */
static const char *word(const PortalPrefs *p,enum Word which)
{
    return p && p->words ? p->words->text[which] : word_standard(which);
}

/* It is data: signs of HTML stay text, and only the named values are filled in. */
static void say2(FILE *f,const PortalPrefs *p,enum Word which,const char *key,const char *value,const char *other,const char *second)
{
    for (const char *s=word(p,which);*s;) {
        if (key && !strncmp(s,key,strlen(key))) { text(f,value); s+=strlen(key); }
        else if (other && !strncmp(s,other,strlen(other))) { text(f,second); s+=strlen(other); }
        else escape(f,*s++);
    }
    if (!p || !p->words || !p->words->marks) return;
    /* The panel puts its draft in place of the mark, with these values. */
    if (key) fprintf(f,"%s%s\x1f",key,value);
    if (other) fprintf(f,"%s%s\x1f",other,second);
    fputs(WORD_ENDS,f);
}
static void say1(FILE *f,const PortalPrefs *p,enum Word which,const char *key,const char *value) { say2(f,p,which,key,value,NULL,NULL); }
static void say(FILE *f,const PortalPrefs *p,enum Word which) { say2(f,p,which,NULL,NULL,NULL,NULL); }
static void count(FILE *f,const PortalPrefs *p,enum Word which,int n)
{
    char digits[40];
    numeral(digits,n);
    say1(f,p,which,"{n}",digits);
}
/* Title and message. The message can be hidden. */
static void heads(FILE *f,const PortalPrefs *p,enum Word title,enum Word message)
{
    fputs("<h1>",f);
    say(f,p,title);
    fputs("</h1>",f);
    if (!*word(p,message)) return;
    fputs("<p>",f);
    say(f,p,message);
    fputs("</p>",f);
}
/* A button that leads somewhere. path and icon are fixed. */
static void go(FILE *f,const PortalPrefs *p,const char *look,const char *path,const char *icon,enum Word which)
{
    if (!*word(p,which)) return;
    fprintf(f,"<a%s href=%s>%s",look,path,icon);
    say(f,p,which);
    fputs("</a>",f);
}
/* Between two lines of a list: the name of the next one. */
static void line(FILE *f,const PortalPrefs *p,enum Word name)
{
    fputs("</dd><dt>",f);
    say(f,p,name);
    fputs("</dt><dd>",f);
}

static void day(char out[32],int date)
{
    snprintf(out,32,"%02d/%02d/%04d",date%100,date/100%100,date/10000);
}

/* {date} is the day the internet ends, {due} the day the bill was due. They
 * are the same once the internet is off. The words around a number of days
 * change where that number would make no sense, see phrases below. The panel
 * shows the same in its preview, host/payments.js. */
static const struct { const char *with,*zero,*endless; } phrases[]={
    {"আগামী {left} দিনের মধ্যে","আজকের মধ্যে","যত দ্রুত সম্ভব"},
    {"{left} দিনের মধ্যে","আজকের মধ্যে","যত দ্রুত সম্ভব"},
    {"{left}",NULL,"সীমাহীন"},
    /* Keyboards write the same letter in two ways. */
    {"{days} দিন পার হ\xe0\xa7\x9fে গেছে","আজই শেষ তারিখ",NULL},
    {"{days} দিন পার হ\xe0\xa6\xaf\xe0\xa6\xbcে গেছে","আজই শেষ তারিখ",NULL}
};

static size_t phrase(FILE *f,const char *s,const Notice *n)
{
    for (size_t i=0;i<sizeof phrases/sizeof *phrases;i++) {
        size_t size=strlen(phrases[i].with);
        if (strncmp(s,phrases[i].with,size)) continue;
        int value=strstr(phrases[i].with,"{left}") ? n->left : n->days;
        const char *other=!value ? phrases[i].zero : value<0 ? phrases[i].endless : NULL;
        if (other) { fputs(other,f); return size; }
    }
    return 0;
}

static void fill(FILE *f,const char *s,const Notice *n,const char *date)
{
    char due[32];
    day(due,n->access==ALLOW_GRACE ? n->end : n->due);
    while (*s) {
        size_t used=phrase(f,s,n);
        if (used) s+=used;
        else if (!strncmp(s,"{name}",6)) { text(f,n->name); s+=6; }
        else if (!strncmp(s,"{due}",5)) { text(f,due); s+=5; }
        else if (!strncmp(s,"{days}",6)) { bengali(f,n->days); s+=6; }
        else if (!strncmp(s,"{left}",6)) { bengali(f,n->left); s+=6; }
        else if (!strncmp(s,"{bill}",6)) { fprintf(f,"৳%" PRId64,n->bill); s+=6; }
        else if (!strncmp(s,"{date}",6)) { text(f,date); s+=6; }
        else escape(f,*s++);
    }
}

int portal_render(FILE *f,const Notice *n,const PortalPrefs *p)
{
    return portal_render_page(f,n,p,PAGE_PREVIEW,NULL);
}

/* One look for every page: a quiet card in the light or dark colours of the phone,
 * thin type and one accent. Phones show some of these pages in a little window over
 * the connection check, so nothing is loaded. The panel's preview repeats the look,
 * host/premium.css. chip is the word in the corner, or W_NONE. With a title the page
 * is about no customer and has no corner. */
static void open_page(FILE *f,const PortalPrefs *p,enum Word title,const char *head,const char *style,const char *sign,enum Word chip,int months)
{
    const char *brand=title ? NULL : p->brand;
    /* The name of this system says nothing to a customer. An own name is shown. */
    bool own=brand && strcmp(brand,"Kahaf OS");
    fprintf(f,"<!doctype html><html lang=bn><meta charset=utf-8>"
          "<meta name=viewport content='width=device-width, initial-scale=1'>%s<title>",head);
    text(f,title ? word(p,title) : own ? brand : "ইন্টারনেট");
    fputs("</title><style>"
          ":root{color-scheme:light dark;--b:#f5f6f8;--c:#fff;--i:#111922;--m:#5f6b7b;--l:#e7eaef;--n:#f2f4f7;--a:#0b7590;--o:#fff;--k:#0a6e87;--w:#e7f"
          "4f8;--e:#c6ced8}"
          "@media(prefers-color-scheme:dark){:root{--b:#0a0d12;--c:#12161e;--i:#e9edf3;--m:#98a3b2;--l:#222936;--n:#1a1f29;--a:#4bb4d0;--o:#04161d;--k:"
          "#74cbe0;--w:#11303a;--e:#384252}}"
          "*{box-sizing:border-box}"
          "body{margin:0;background:var(--b);color:var(--i);font:400 15px/1.65 Geist,system-ui,'Noto Sans Bengali',sans-serif;-webkit-text-size-adjust:"
          "100%;-webkit-font-smoothing:antialiased}"
          "b{font-weight:500}"
          "main{max-width:430px;margin:0 auto;padding:0 16px 28px;overflow-wrap:anywhere}"
          "header{display:flex;align-items:center;justify-content:space-between;gap:12px;min-height:72px;padding:14px 4px;font-size:17px;font-weight:50"
          "0;line-height:1.35}"
          "header>span{display:flex;align-items:center;gap:10px;min-width:0}"
          "header>span>svg{width:36px;height:36px;padding:9px;border-radius:11px;background:var(--w);color:var(--k)}"
          "em{display:flex;flex:none;align-items:center;gap:6px;min-height:30px;padding:3px 12px;border-radius:99px;background:var(--t);color:var(--s);"
          "font-size:13px;font-style:normal;font-weight:500}"
          "em svg{width:14px;height:14px;stroke-width:1.8}"
          "svg{flex:none;fill:none;stroke:currentColor;stroke-width:1.5;stroke-linecap:round;stroke-linejoin:round}"
          "article,form{margin-bottom:12px;padding:22px 20px;border:1px solid var(--l);border-radius:20px;background:var(--c);box-shadow:0 1px 2px #101"
          "82808,0 12px 32px -16px #1018281f}"
          "article form{margin:0;padding:0;border:0;background:none;box-shadow:none}"
          "h1{margin:0;font-size:21px;font-weight:500;line-height:1.4;letter-spacing:-.01em;text-wrap:balance}"
          "h1+p{margin:6px 0 0;font-size:14.5px;line-height:1.65;color:var(--m);white-space:pre-wrap;text-wrap:pretty}"
          "hr{height:0;margin:18px 0;border:0;border-top:1px solid var(--l)}"
          "main>a,button,summary{display:flex;align-items:center;justify-content:center;gap:9px;width:100%;min-height:50px;margin-top:10px;padding:10px"
          " 16px;border:1px solid var(--l);border-radius:14px;background:var(--c);color:var(--i);font:inherit;font-size:15px;line-height:1.4;text-align"
          ":center;text-decoration:none;cursor:pointer}"
          "main>.info,button,summary{border-color:transparent;background:var(--a);color:var(--o);font-weight:500}"
          "main>a:active,button:active,summary:active{transform:scale(.985)}"
          ":focus-visible{outline:2px solid var(--k);outline-offset:2px}"
          "main>a>svg,summary>svg{width:18px;height:18px}"
          "dl{display:grid;grid-template-columns:auto minmax(0,1fr);margin:0;font-size:14px}"
          "dt,dd{margin:0;padding:9px 0;border-top:1px solid var(--l);color:var(--m)}"
          "dt:first-child,dt:first-child+dd{border:0}"
          "dd{padding-left:14px;text-align:right;color:var(--i);font-variant-numeric:tabular-nums}"
          /* The next step stays in reach at the lower edge while the page is longer than the phone, but not on a low screen, where it would cover the QR in a screenshot. */
          "@media(min-height:700px){main>.info{position:sticky;z-index:2;bottom:12px;box-shadow:0 0 0 4px var(--b)}}"
          "article>details{margin-top:14px;border-top:1px solid var(--l)}"
          "article>details>summary{min-height:44px;margin:0 0 -10px;padding:8px 0 0;background:none;color:var(--k);font-size:14px;font-weight:400}"
          "article>details>summary:after{content:'';width:6px;height:6px;margin:-3px 0 0 2px;border:solid;border-width:0 1.5px 1.5px 0;transform:rotate"
          "(45deg)}"
          "article>details[open]>summary:after{margin-top:3px;transform:rotate(225deg)}"
          "article>details>dl{padding-top:12px}"
          /* On a wide screen the steps stand beside the card. */
          "@media(min-width:860px){main:has(>a,>form){display:grid;max-width:860px;grid-template-columns:430px minmax(0,1fr);grid-template-rows:auto re"
          "peat(12,max-content) 1fr;gap:0 20px;align-items:start}main:has(>a,>form)>*{grid-column:2}main:has(>a,>form)>header{grid-column:1/-1}main:has"
          "(>a,>form)>article{grid-column:1;grid-row:2/span 13}main>header+article+*{margin-top:0}}"
          "footer{padding-top:20px;text-align:center;font-size:12.5px;color:var(--m)}"
          "footer b{font-weight:400}"
          "footer a{color:inherit;text-decoration:none}",f);
    fprintf(f,"%s</style><main>",style);
    if (!brand) return;
    fputs("<header>",f);
    fputs("<span><svg viewBox='0 0 24 24' aria-hidden=true>" WAVES "</svg>",f);
    if (own) text(f,brand);
    fputs("</span>",f);
    if (!chip) return;
    fprintf(f,"<em>%s",sign);
    count(f,p,chip,months);
    fputs("</em>",f);
}

static void close_page(FILE *f)
{
    fputs("<footer>Developed by <b>Tanvirul Islam</b><br><a href=\"https://devtanvirul.com/\" rel=\"noopener noreferrer\">devtanvirul.com</a>"
          "</footer></main></html>",f);
}

/* No script: the numbers are one column that moves up by a line each second. */
static void countdown(FILE *f,const PortalPrefs *p,int seconds)
{
    fputs("<div role=timer aria-label=\"",f);
    bengali(f,seconds);
    fputc(' ',f);
    text(f,word(p,W_COUNTDOWN));
    fputs("\"><u><i>",f);
    for (int i=seconds;i;i--) { bengali(f,i); if (i>1) fputs("<br>",f); }
    fputs("</i></u> ",f);
    say(f,p,W_COUNTDOWN);
    fputs("<s></s></div>",f);
}

static void close_link(FILE *f,const PortalPrefs *p) { go(f,p," class=ok","/done","",W_BTN_OK); }
static void acknowledge(FILE *f,const PortalPrefs *p,const char *token)
{
    fprintf(f,"<form method=post action=/ack><input type=hidden name=token value=%s><button type=submit>",token);
    say(f,p,W_BTN_OK);
    fputs("</button></form>",f);
}

bool portal_pays(const PortalPrefs *p,enum Access access)
{
    return p && p->qr && p->qr->side && p->qr->shown&QR_ON &&
        ((access==ALLOW_GRACE && p->qr->shown&QR_GRACE) || (access==NOTICE_ONLY && p->qr->shown&QR_EXPIRED));
}

/* One line for each row of modules, dashes where they are dark. */
static void modules(FILE *f,const PayQr *q)
{
    fprintf(f,"<svg class=qr viewBox='-4 -4 %d %d' role=img aria-label='বাংলা QR'><path d='",q->side+8,q->side+8);
    for (unsigned y=0;y<q->side;y++) {
        unsigned last=0;
        bool some=false;
        for (unsigned x=0;x<q->side;) {
            if (!payqr_dark(q,x,y)) { x++; continue; }
            unsigned from=x;
            while (x<q->side && payqr_dark(q,x,y)) x++;
            if (some) fprintf(f,"m%u 0h%u",from-last,x-from);
            else fprintf(f,"M%u %u.5h%u",from,y,x-from);
            some=true;
            last=x;
        }
    }
    fputs("'/></svg>",f);
}

/* WhatsApp wants the number with its country and without signs. */
static bool international(const char *phone,char out[20])
{
    if (*phone=='+') phone++;
    bool local=strlen(phone)==11 && !strncmp(phone,"01",2);
    if (!local && (strlen(phone)<11 || *phone=='0')) return false;
    snprintf(out,20,"%s%s",local ? "88" : "",phone);
    return true;
}

/* page is its letter in WHATSAPP_PAGES. Without an own choice of the pages the
 * button follows the apps that stay open, where it always was: usual. Where the
 * internet may be off, a link of the web would not load, so the app opens. */
static void whatsapp(FILE *f,const PortalPrefs *p,const char *phone,char page,bool usual)
{
    const Words *w=p->words;
    bool sample=w && w->marks;
    if (!sample && !(w && w->own[W_WHATSAPP_ON] ? strchr(w->text[W_WHATSAPP_ON],page)!=NULL :
        usual && p->qr && p->qr->open&OPEN_ON && p->qr->open&OPEN_WHATSAPP)) return;
    const char *to=sample ? "" : word(p,W_WHATSAPP_TO);
    char number[20]="";
    if (sample) fprintf(f,"<a class=\"chat %c%s\" href=/>",page,usual && w->own[W_WHATSAPP_ON] ? " usual" : "");
    else {
        const char *rest="";
        if (!strncmp(to,"https://wa.me/",14)) {
            size_t n=strspn(to+14,"0123456789");
            if (n>=8 && n<=15 && (!to[14+n] || !strncmp(to+14+n,"?text=",6))) {
                snprintf(number,sizeof number,"%.*s",(int)n,to+14);
                rest=to+14+n;
            }
        } else if (strncmp(to,"https://",8) && !international(*to ? to : phone,number)) return;
        if (!*number) { fputs("<a href=\"",f); text(f,to); }
        else if (page=='o') { fprintf(f,"<a href=\"https://wa.me/%s",number); text(f,rest); }
        else {
            fprintf(f,"<a href=\"whatsapp://send?phone=%s",number);
            if (*rest) { fputs("&amp;",f); text(f,rest+1); }
        }
        fputs("\" rel=\"noopener noreferrer\">",f);
    }
    fputs(CHAT,f);
    say(f,p,W_BTN_WHATSAPP);
    fputs("</a>",f);
}

static void call(FILE *f,const PortalPrefs *p,const char *phone,enum Word which)
{
    if (!*phone || !*word(p,which)) return;
    fprintf(f,"<a href=\"tel:%s\">" PHONE "<span>",phone);
    say(f,p,which);
    fputs(" · ",f);
    text(f,p->support);
    fputs("</span></a>",f);
}

static enum Word bill_name(const Notice *n)
{
    return n->bill==n->fee && !n->months ? W_BILL_MONTH : W_BILL_TOTAL;
}

/* The word in the corner: how many months are due, as long as the internet is on. */
static enum Word chip(const Notice *n)
{
    return n->access!=ALLOW_GRACE ? W_CHIP_ENDED : n->months ? W_CHIP_MONTHS : W_CHIP_GRACE;
}

/* A customer who pays next month has words of its own, because the other texts
 * speak about one bill and its date. */
static void later(FILE *f,const Notice *n,const PortalPrefs *p,const char *date)
{
    bool grace=n->access==ALLOW_GRACE;
    count(f,p,grace ? W_LATER : W_LATER_ENDED,n->months);
    fputs("</h1><p>",f);
    if (!grace) count(f,p,W_LATER_ENDED_TEXT,n->months);
    else if (n->left>3) say1(f,p,W_LATER_DATE,"{date}",date);
    else count(f,p,n->left ? W_LATER_DAYS : W_LATER_TODAY,n->left);
}

/* Credit that already counts toward the oldest unpaid month. */
static bool part(const Notice *n) { return n->months && n->credit>0 && n->credit<n->fee; }

enum { MONTH_ROWS=12 };
static void months(FILE *f,const Notice *n,const PortalPrefs *p)
{
    int rows=n->months>MONTH_ROWS ? MONTH_ROWS-1 : n->months;
    for (int i=1;i<=rows;i++) {
        int from,to;
        char first[24],last[24];
        int64_t sum=n->fee;
        billing_month(&n->plan,i,&from,&to);
        if (i==1 && part(n)) {
            /* A part of a month pays for its first days, a thirtieth of the fee each. */
            int paid=billing_shift(from,(int)(n->credit*30/n->fee));
            from=paid<to ? paid : to;
            sum-=n->credit;
        }
        snprintf(first,sizeof first,"%02d/%02d",from%100,from/100%100);
        snprintf(last,sizeof last,"%02d/%02d",to%100,to/100%100);
        fputs("</dd><dt>",f);
        say2(f,p,W_MONTH_ROW,"{from}",first,"{to}",last);
        fprintf(f,"</dt><dd>৳%" PRId64,sum);
    }
    if (rows==n->months) return;
    fputs("</dd><dt>",f);
    count(f,p,W_MONTH_MORE,n->months-rows);
    fprintf(f,"</dt><dd>৳%" PRId64,(n->months-rows)*n->fee);
}

static void step(FILE *f,const PortalPrefs *p,enum Word which,enum Word more,const char *bill)
{
    fputs("<li><b>",f);
    say1(f,p,which,"{bill}",bill);
    fputs("</b>",f);
    if (*word(p,more)) { fputs("<br><span>",f); say(f,p,more); fputs("</span>",f); }
    fputs("</li>",f);
}

static void pay(FILE *f,const Notice *n,const PortalPrefs *p,bool link)
{
    const PayQr *q=p->qr;
    char bill[32];
    snprintf(bill,sizeof bill,"৳%" PRId64,n->bill);
    fputs(CUT "<div class=pay><div class=amt><span>",f);
    say(f,p,bill_name(n));
    fprintf(f,"</span><strong>%s</strong></div>",bill);
    modules(f,q);
    if (*q->name) {
        fputs("<div class=to>",f);
        say(f,p,W_PAY_TO);
        fputs(" <b>",f);
        text(f,q->name);
        fputs("</b></div>",f);
    }
    fputs("</div>" CUT "<ol>",f);
    step(f,p,W_STEP1,W_STEP1_MORE,bill);
    step(f,p,W_STEP2,W_STEP2_MORE,bill);
    step(f,p,W_STEP3,W_STEP3_MORE,bill);
    fputs("</ol></article>",f);
    if (link) go(f,p," class=info","/paid",TICK,W_BTN_SENT);
}

/* The bill in large figures. */
#define BILL ".amt,section{display:flex;flex-wrap:wrap;align-items:flex-end;justify-content:space-between;gap:0 12px;font-size:14px;color:var(--m)}" \
    "strong{font-size:42px;font-weight:400;line-height:1.1;letter-spacing:-.045em;color:var(--i);font-variant-numeric:tabular-nums}"

#define PAY_STYLE ".qr{display:block;width:100%%;max-width:%dpx;margin:14px auto 8px;padding:6px;border-radius:16px;background:#fff;box-shadow:0 0 0 1px var(--l);" \
    "stroke:#000;stroke-width:1;stroke-linecap:butt;shape-rendering:crispEdges}" \
    ".to{text-align:center;color:var(--m)}ol{margin:0;padding:0;font-size:14px;line-height:1.6;color:var(--m);" \
    "list-style:none;counter-reset:n}li{position:relative;padding-left:40px;counter-increment:n}li+li{margin-top:14px}" \
    "li:before{content:counter(n,bengali);position:absolute;left:0;top:0;width:27px;height:27px;border-radius:50%%;background:var(--w);color:var(--k);" \
    "font-size:13.5px;line-height:27px;text-align:center}li b{font-size:14.5px;color:var(--i)}" \
    "main>details>summary{border-color:var(--l);background:var(--c);color:var(--i);font-weight:400}main>details dl{margin-top:10px;padding:8px 20px;border:1px solid var(--l);border-radius:16px;background:var(--c)}" \
    ".open{padding:16px 0 4px;font-size:13.5px;text-align:center;color:var(--m)}" \
    ".open i{display:inline-block;margin:6px 3px 0;padding:2px 12px;border:1px solid var(--l);border-radius:99px;background:var(--c);color:var(--i);font-style:normal}"

/* What is left of the time as a ring that empties: green, orange in the last
 * three days and red on the last one. */
static void ring(FILE *f,const PortalPrefs *p,int gone,int left,enum Word until,const char *date)
{
    if (left<0 || gone<0 || gone+left<1) return;
    fprintf(f,"<div class=%s><svg viewBox='0 0 120 120' aria-hidden=true><circle cx=60 cy=60 r=50 />"
            "<circle cx=60 cy=60 r=50 pathLength=100 stroke-dasharray='%d.1 100' transform='rotate(-90 60 60)'/></svg><p><b>",
            !left ? "\"trip last\"" : left<=3 ? "\"trip soon\"" : "trip",left*100/(gone+left));
    bengali(f,left);
    fputs("</b>",f);
    say(f,p,W_LEFT_DAYS);
    fputs("</p><div>",f);
    if (*word(p,left ? W_LEFT : W_LEFT_NONE)) { fputs("<b>",f); say(f,p,left ? W_LEFT : W_LEFT_NONE); fputs("</b>",f); }
    fputs("<span>",f);
    say(f,p,until);
    fprintf(f,"</span><b>%s</b></div></div>",date);
}
/* The month of an active customer: the plan runs for about 30 days. */
static void month(FILE *f,const Notice *n,const PortalPrefs *p)
{
    char date[32];
    if (!n->fee || !n->end || n->left<0) return;
    day(date,n->end);
    ring(f,p,n->left<30 ? 30-n->left : 0,n->left,W_UNTIL,date);
}
#define TRIP ".trip{--part:#1fa971;position:relative;display:flex;align-items:center;gap:16px;margin-top:18px}" \
    ".soon{--part:#f0a31e}.last{--part:#dc4055}.trip svg{width:88px;height:88px;stroke:var(--l);stroke-width:8}circle+circle{stroke:var(--part)}" \
    ".trip p{position:absolute;left:0;width:88px;margin:0;font-size:12px;line-height:1.2;text-align:center;color:var(--m)}" \
    ".trip p b{display:block;font-size:28px;font-weight:400;line-height:1.1;color:var(--i)}" \
    ".trip div{display:grid;min-width:0;font-size:13.5px;color:var(--m)}.trip div b{font-size:16px;color:var(--i)}"

/* A same-origin referrer lets browsers send a usable Origin with the form.
 * With no-referrer they send "Origin: null" instead. */
int portal_render_page(FILE *f,const Notice *n,const PortalPrefs *p,enum PortalView view,const char *token)
{
    if (token && (strlen(token)!=32 || strspn(token,"0123456789abcdef")!=32)) return BAD_INPUT;
    if (!f || !n || !p || (n->access!=ALLOW_GRACE && n->access!=NOTICE_ONLY)) return BAD_INPUT;
    bool grace=n->access==ALLOW_GRACE;
    const char *title=grace ? p->grace_title : p->expired_title;
    const char *message=grace ? p->grace_message : p->expired_message;
    char phone[17]={0},date[32]="সীমাহীন";
    if (!portal_valid(p) || (*p->support && !dial(p->support,phone)) ||
        !panel_text(n->name,sizeof n->name,128) ||
        (p->show_phone && !panel_text(n->phone,sizeof n->phone,32))) return BAD_INPUT;
    if (n->due) day(date,n->due);
    if ((!grace && view==PAGE_TIMED) || (view==PAGE_BRIEF && (grace || !n->months))) return BAD_INPUT;
    bool button=grace && view!=PAGE_PREVIEW;
    char head[256],timer[768]="";
    snprintf(head,sizeof head,"<meta http-equiv=Content-Security-Policy content=\"default-src 'none'; "
             "style-src 'unsafe-inline'; form-action %s; base-uri 'none'\"><meta name=referrer content=%s>",
             token ? "'self'" : "'none'",token ? "same-origin" : "no-referrer");
    /* The line in the corner runs out with the seconds. */
    if (view==PAGE_TIMED) snprintf(timer,sizeof timer,
        "header div{position:relative;flex:none;padding:5px 13px 7px;border-radius:11px;overflow:hidden;background:var(--t);font-size:13.5px;color:var(--s)}"
        "div u{display:inline-block;height:1.35em;overflow:hidden;"
        "vertical-align:bottom;text-decoration:none;font-weight:500}"
        "div u i{display:block;font-style:normal;text-align:right;animation:n %ds steps(%d) forwards}"
        "s{position:absolute;left:0;right:0;bottom:0;height:2px;background:var(--s);transform-origin:left;"
        "animation:s %ds linear forwards}@keyframes n{to{transform:translateY(-%.4f%%)}}"
        "@keyframes s{to{transform:scaleX(0)}}",p->seconds-1,p->seconds-1,p->seconds,
        100.0*(p->seconds-1)/p->seconds);
    bool pays=portal_pays(p,n->access) && view!=PAGE_TIMED && view!=PAGE_BRIEF;
    /* On a page that stays, what the bill is made of opens on a tap, as it does under a payment QR. */
    bool folds=!pays && view!=PAGE_TIMED && view!=PAGE_BRIEF && *word(p,W_BTN_BILL);
    char style[5120],code[2048]="";
    /* A code with many modules needs more room for the camera. */
    if (pays) snprintf(code,sizeof code,PAY_STYLE,p->qr->side>45 ? 300 : 260);
    snprintf(style,sizeof style,"%s" BILL TRIP
          "summary{list-style:none}summary::-webkit-details-marker{display:none}"
          "details p{margin:0;padding:12px 4px 4px;font-size:14px;color:var(--m);white-space:pre-wrap}main>form{margin:0;padding:0;border:0;background:none;box-shadow:none}%s%s",
          grace ? WARN : BAD,timer,code);
    open_page(f,p,W_NONE,head,style,grace ? SIGN(CLOCK) : SIGN(LOCK),view==PAGE_TIMED ? W_NONE : chip(n),n->months);
    if (view==PAGE_TIMED) countdown(f,p,p->seconds);
    fputs("</header><article><h1>",f);
    if (n->months) later(f,n,p,date);
    else {
        fill(f,title,n,date);
        fputs("</h1><p>",f);
        fill(f,message,n,date);
    }
    fputs("</p>",f);
    if (grace) ring(f,p,n->days,n->left,W_LAST_TIME,date);
    if (pays) {
        pay(f,n,p,view==PAGE_OPEN && !n->spent);
        fputs("<details><summary>",f);
        say(f,p,W_BTN_BILL);
        fputs("</summary><dl><dt>",f);
    } else {
        fputs(CUT "<section>",f);
        say(f,p,bill_name(n));
        fprintf(f,"<strong>৳%" PRId64 "</strong></section>",n->bill);
        if (folds) { fputs("<details><summary>",f); say(f,p,W_BTN_BILL); fputs("</summary>",f); }
        fputs(folds ? "<dl><dt>" : CUT "<dl><dt>",f);
    }
    say(f,p,W_CUSTOMER);
    fputs("</dt><dd>",f);
    text(f,n->name);
    if (p->show_phone && *n->phone) { line(f,p,W_MOBILE); text(f,n->phone); }
    if (n->months) months(f,n,p);
    else if (n->periods>1) {
        Notice item=*n;
        item.months=n->periods;
        item.credit=0;  /* It has a line of its own here. */
        months(f,&item,p);
    }
    else if (n->bill!=n->fee) { line(f,p,W_BILL_MONTH); fprintf(f,"৳%" PRId64,n->fee); }
    if (n->extra) {
        fputs("</dd><dt>",f);
        count(f,p,W_EXTRA,n->extra_days);
        fprintf(f,"</dt><dd>৳%" PRId64,n->extra);
    }
    if (!n->months || (n->credit && !part(n))) { line(f,p,W_CREDIT); fprintf(f,"৳%" PRId64,n->credit); }
    line(f,p,n->months ? (grace ? W_LATER_LAST : W_LATER_WAS) : grace ? W_LAST_TIME : W_ENDED_ON);
    fprintf(f,"%s</dd></dl>%s",date,folds ? "</details>" : "");
    if (!pays) fputs("</article>",f);
    if (view==PAGE_TIMED || view==PAGE_BRIEF) {
        /* Reading takes longer than the countdown, so the details open on a page that stays. */
        bool code=portal_pays(p,n->access);
        go(f,p," class=info","/bill",code ? QR : WALLET,code ? W_BTN_QR : W_BTN_INFO);
    } else if (pays) {
        if (*p->contact) { fputs("<p>",f); fill(f,p->contact,n,date); fputs("</p>",f); }
        fputs("</details>",f);
        static const struct { int bit; enum Word name; } apps[]={{OPEN_BKASH,W_APP_BKASH},{OPEN_NAGAD,W_APP_NAGAD},{OPEN_WHATSAPP,W_APP_WHATSAPP}};
        if (!grace && p->qr->open&OPEN_ON && p->qr->open&(OPEN_BKASH|OPEN_NAGAD|OPEN_WHATSAPP)) {
            fputs("<div class=open>",f);
            say(f,p,W_STAYS);
            fputs("<br>",f);
            for (size_t i=0;i<3;i++) if (p->qr->open&apps[i].bit) { fputs("<i>",f); say(f,p,apps[i].name); fputs("</i>",f); }
            fputs("</div>",f);
        }
    } else {
        fprintf(f,"<details%s><summary>" WALLET,button ? " open" : "");
        say(f,p,W_BTN_INFO);
        fputs("</summary><p>",f);
        fill(f,*p->contact ? p->contact : "বিল পরিশোধের জন্য নেটওয়ার্ক অ্যাডমিনের সঙ্গে যোগাযোগ করুন।",n,date);
        fputs("</p></details>",f);
    }
    whatsapp(f,p,phone,grace ? 'g' : 'd',pays);
    call(f,p,phone,W_BTN_CONTACT);
    if (button) {
        if (token) acknowledge(f,p,token);
        else close_link(f,p);
    }
    close_page(f);
    return fflush(f) || ferror(f) ? DB_ERROR : OK;
}

static void customer(FILE *f,const Notice *n,const PortalPrefs *p)
{
    if (!*n->name) return;
    fputs(CUT "<dl><dt>",f);
    say(f,p,W_CUSTOMER);
    fputs("</dt><dd>",f);
    text(f,n->name);
    if (p->show_phone && *n->phone) { line(f,p,W_MOBILE); text(f,n->phone); }
    fputs("</dd></dl>",f);
}

static bool phone_of(const PortalPrefs *p,char out[17])
{
    *out=0;
    return !*p->support || dial(p->support,out);
}

static void value(FILE *f,const char *s)
{
    fputs(" value=\"",f);
    text(f,s);
    fputc('"',f);
}

int portal_render_tell(FILE *f,const Notice *n,const PortalPrefs *p,const Typed *typed,enum Word why)
{
    if (!f || !n || !p || !portal_valid(p) || (n->access!=ALLOW_GRACE && n->access!=NOTICE_ONLY)) return BAD_INPUT;
    static const Typed none;
    if (!typed) typed=&none;
    open_page(f,p,W_NONE,"",BAD BILL
          "label{display:block;margin-top:16px;font-size:14px;color:var(--m)}"
          "input,select{display:block;width:100%;height:48px;margin-top:6px;padding:0 14px;border:1px solid var(--e);border-radius:13px;"
          "background:var(--c);color:var(--i);font:400 16px Geist,system-ui,'Noto Sans Bengali',sans-serif}#tx{text-transform:uppercase}"
          "#last{font-family:ui-monospace,Menlo,monospace;letter-spacing:.3em}"
          "form b{display:block;margin-top:14px;padding:10px 14px;border-radius:12px;background:#dc40551f;color:var(--i);font-size:13.5px;font-weight:400;line-height:1.5}"
          "button{margin-top:20px}",SIGN(LOCK),chip(n),n->months);
    fputs("</header><article>",f);
    heads(f,p,W_TELL,W_TELL_TEXT);
    fputs(CUT "<section>",f);
    say(f,p,W_BILL_TOTAL);
    fprintf(f,"<strong>৳%" PRId64 "</strong></section><form method=post action=/paid>",n->bill);
    if (why) { fputs("<b role=alert>",f); say(f,p,why); fputs("</b>",f); }
    fputs("<label for=name>",f);
    say(f,p,W_TELL_NAME);
    fputs("</label><input id=name name=name required maxlength=40 autocomplete=name",f);
    value(f,typed->name);
    fputs("><label for=amount>",f);
    say(f,p,W_TELL_AMOUNT);
    fputs("</label><input id=amount name=amount required maxlength=10 inputmode=numeric autocomplete=off",f);
    value(f,typed->amount);
    fputs("><label for=last>",f);
    say(f,p,W_TELL_LAST);
    fputs("</label><input id=last name=last required maxlength=16 inputmode=numeric autocomplete=off",f);
    value(f,typed->last);
    fputs("><label for=way>",f);
    say(f,p,W_TELL_WAY);
    fputs("</label><select id=way name=way>",f);
    static const struct { int method; enum Word name; } ways[]={{2,W_APP_BKASH},{3,W_APP_NAGAD},{4,W_WAY_BANK},{5,W_WAY_OTHER}};
    for (size_t i=0;i<sizeof ways/sizeof *ways;i++) {
        fprintf(f,"<option value=%d%s>",ways[i].method,typed->method==ways[i].method ? " selected" : "");
        say(f,p,ways[i].name);
        fputs("</option>",f);
    }
    fputs("</select><label for=tx>",f);
    say(f,p,W_TELL_TX);
    fputs("</label><input id=tx name=tx maxlength=32 autocomplete=off autocapitalize=characters spellcheck=false",f);
    value(f,typed->tx);
    fputs("><button type=submit>",f);
    say(f,p,W_BTN_TELL);
    fputs("</button></form></article>",f);
    go(f,p,"","/bill","",W_BTN_AGAIN_QR);
    close_page(f);
    return fflush(f) || ferror(f) ? DB_ERROR : OK;
}

static void moment(FILE *f,int64_t at)
{
    int minute=(int)((at+21600)%86400/60),hour=minute/60;
    fprintf(f,"%d:%02d %s",hour%12 ? hour%12 : 12,minute%60,hour<12 ? "AM" : "PM");
}

int portal_render_claim(FILE *f,const Notice *n,const PortalPrefs *p,const Claim *c,enum ClaimView view)
{
    char phone[17];
    if (!f || !n || !p || !claim_valid(c) || !portal_valid(p) || !phone_of(p,phone) ||
        !panel_text(n->name,sizeof n->name,128) || (view==CLAIM_FOUND) != (n->access==ALLOW)) return BAD_INPUT;
    static const char *const looks[]={WARN,GOOD,BAD},*const signs[]={SIGN(CLOCK),SIGN(OKAY),SIGN(LOCK)};
    static const enum Word chips[]={W_CHIP_WAIT,W_CHIP_ON,W_CHIP_MISSED};
    char style[1536];
    snprintf(style,sizeof style,"%s%s",looks[view],view!=CLAIM_LOOKING ? TRIP :
          "ol{display:grid;grid-template-columns:repeat(3,1fr);margin:0;padding:0;list-style:none;text-align:center;font-size:13px;line-height:1.45;color:var(--m)}"
          "li{position:relative;padding-top:42px}li:before{content:'';position:absolute;top:15px;left:-50%;width:100%;height:2px;background:var(--l)}"
          "li:first-child:before{display:none}li:nth-child(2):before{background:#1fa971}"
          "li svg{position:absolute;z-index:1;top:0;left:calc(50% - 16px);width:32px;height:32px;padding:8px;border-radius:50%;background:var(--n);"
          "color:var(--m);stroke-width:1.8;box-shadow:0 0 0 4px var(--c)}li:first-child svg{background:#1fa971;color:#fff}li:nth-child(2) svg{background:var(--t);color:var(--s)}");
    open_page(f,p,W_NONE,"",style,signs[view],chips[view],0);
    fputs("</header><article>",f);
    if (view==CLAIM_FOUND) {
        heads(f,p,W_PAID,W_PAID_TEXT);
        month(f,n,p);
        fputs(CUT "<dl>",f);
        if (n->paid) { fputs("<dt>",f); say(f,p,W_PAID_AMOUNT); fprintf(f,"</dt><dd>৳%" PRId64 "</dd>",n->paid); }
        fputs("<dt>",f);
        say(f,p,W_PAID_DUE);
        fputs("</dt><dd>",f);
        say(f,p,W_PAID_NONE);
        if (n->fee) { line(f,p,W_PAID_UNTIL); fprintf(f,"%02d/%02d/%04d",n->end%100,n->end/100%100,n->end/10000); }
        fputs("</dd></dl></article>",f);
        whatsapp(f,p,phone,'o',false);
    } else {
        bool grace=n->access==ALLOW_GRACE,wait=view==CLAIM_LOOKING;
        heads(f,p,wait ? W_WAIT : W_MISSED,!wait ? W_MISSED_TEXT : grace ? W_WAIT_GRACE : W_WAIT_ENDED);
        /* What is done, what goes on now, and what follows. */
        if (wait) {
            static const struct { const char *sign; enum Word name; } way[]={{TICK,W_WAY1},
                {"<svg viewBox='0 0 24 24' aria-hidden=true>" CLOCK "</svg>",W_WAY2},{"<svg viewBox='0 0 24 24' aria-hidden=true>" WAVES "</svg>",W_WAY3}};
            fputs(CUT "<ol>",f);
            for (size_t i=0;i<3;i++) { fprintf(f,"<li>%s",way[i].sign); say(f,p,way[i].name); fputs("</li>",f); }
            fputs("</ol>",f);
        }
        fputs(CUT "<dl><dt>",f);
        say(f,p,W_SENT_NAME);
        fputs("</dt><dd>",f);
        text(f,c->name);
        line(f,p,W_SENT_AMOUNT);
        fprintf(f,"৳%" PRId64,c->amount);
        line(f,p,W_SENT_LAST);
        text(f,c->last);
        if (*c->tx) { line(f,p,W_SENT_TX); text(f,c->tx); }
        line(f,p,W_SENT_AT);
        moment(f,c->at);
        line(f,p,W_BILL_TOTAL);
        fprintf(f,"৳%" PRId64 "</dd></dl></article>",n->bill);
        if (!wait && portal_pays(p,n->access)) go(f,p," class=info","/bill",QR,W_BTN_AGAIN_QR);
        whatsapp(f,p,phone,'s',true);
        call(f,p,phone,W_BTN_CALL);
        if (grace) close_link(f,p);
    }
    close_page(f);
    return fflush(f) || ferror(f) ? DB_ERROR : OK;
}

int portal_render_done(FILE *f,const PortalPrefs *p,bool bill)
{
    if (!f || !p || !portal_valid(p)) return BAD_INPUT;
    open_page(f,p,W_NONE,"",GOOD "h1{font-size:22px}",SIGN(OKAY),W_CHIP_DONE,0);
    fputs("</header><article><h1>",f);
    say(f,p,W_DONE);
    fputs("</h1></article>",f);
    if (bill) go(f,p,"","/bill","",W_BTN_BACK);
    close_page(f);
    return fflush(f) || ferror(f) ? DB_ERROR : OK;
}

/* The internet works and nothing is due. */
int portal_render_on(FILE *f,const Notice *n,const PortalPrefs *p,bool welcome)
{
    if (!f || !n || !p || n->access!=ALLOW || !portal_valid(p) || !panel_text(n->name,sizeof n->name,128) ||
        (p->show_phone && !panel_text(n->phone,sizeof n->phone,32))) return BAD_INPUT;
    char phone[17];
    if (!phone_of(p,phone)) return BAD_INPUT;
    open_page(f,p,W_NONE,"",GOOD TRIP,SIGN(OKAY),n->fee ? W_CHIP_ON : W_CHIP_FREE,0);
    fputs("</header><article>",f);
    heads(f,p,welcome ? W_WELCOME : W_ON,welcome ? W_WELCOME_TEXT : W_ON_TEXT);
    month(f,n,p);
    customer(f,n,p);
    fputs("</article>",f);
    whatsapp(f,p,phone,'o',false);
    close_page(f);
    return fflush(f) || ferror(f) ? DB_ERROR : OK;
}

/* A link to a page of its own, because this one opens itself again after a
 * while and would lose what somebody types. No script, so the router checks. */
static void guest_code(FILE *f,const PortalPrefs *p,enum GuestView view)
{
    static const enum Word wrong[]={[GUEST_WRONG]=W_GUEST_NO,[GUEST_FULL]=W_GUEST_MANY,[GUEST_WAIT]=W_GUEST_LATER};
    if (view==GUEST_NONE) return;
    go(f,p," class=guest id=guest","/guest#guest",GIFT,W_BTN_GUEST);
    if (view==GUEST_LINK) return;
    fputs("<form method=post action=/guest#guest><label for=code>",f);
    say(f,p,W_GUEST);
    fprintf(f,"</label><input id=code name=code placeholder=•••••• required maxlength=8 autocomplete=off autocapitalize=characters spellcheck=false%s>",
        view==GUEST_FIELD ? "" : " aria-invalid=true aria-describedby=why");
    if (view!=GUEST_FIELD) { fputs("<b id=why role=alert>",f); say(f,p,wrong[view]); fputs("</b>",f); }
    fputs("<button type=submit>",f);
    say(f,p,W_BTN_JOIN);
    fputs("</button></form>",f);
}

int portal_render_off(FILE *f,const PortalPrefs *p,const Notice *blocked,const uint8_t mac[6],enum GuestView guest)
{
    char phone[17]={0};
    if (!f || !p || !portal_valid(p) || (*p->support && !dial(p->support,phone))) return BAD_INPUT;
    if (blocked && (blocked->access!=DENY || !panel_text(blocked->name,sizeof blocked->name,128) ||
        (p->show_phone && !panel_text(blocked->phone,sizeof blocked->phone,32)))) return BAD_INPUT;
    if (blocked && guest) return BAD_INPUT;
    char style[2048];
    snprintf(style,sizeof style,"%s%s",
          BAD "article>div,section{font-size:14px;color:var(--m);text-align:center}section{margin-top:18px}"
          "code,strong{display:block;font-size:20px;line-height:1.6;font-weight:400;color:var(--i);white-space:nowrap}"
          "code{font-family:ui-monospace,Menlo,monospace;font-size:19px;letter-spacing:-.01em}"
          "div b{display:inline-block;margin-top:4px;padding:2px 12px;border-radius:99px;background:var(--w);color:var(--k);"
          "font-size:13px;font-weight:400}.private b{background:#f0a31e26;color:var(--i)}",guest==GUEST_NONE ? "" :
          "form{margin-top:12px}"
          "label{display:block;font-size:14px;color:var(--m)}"
          "input{display:block;width:100%;height:52px;margin-top:8px;padding:0 10px;border:1px solid var(--e);border-radius:13px;"
          "background:var(--c);color:var(--i);font:400 20px ui-monospace,Menlo,monospace;letter-spacing:.28em;text-align:center;"
          "text-transform:uppercase}[aria-invalid]{border-color:var(--s)}"
          "form b{display:block;margin-top:12px;padding:10px 14px;border-radius:12px;background:#dc40551f;color:var(--i);font-size:13.5px;"
          "font-weight:400;line-height:1.5}button{margin-top:14px}");
    open_page(f,p,W_NONE,"",style,blocked ? SIGN(STOP) : SIGN(WAVES "<path d='M3 3l18 18'/>"),blocked ? W_CHIP_BLOCKED : W_CHIP_NEW,0);
    fputs("</header><article>",f);
    if (blocked) heads(f,p,W_BLOCKED,W_BLOCKED_TEXT);
    else {
        fputs("<h1>",f);
        text(f,p->start_title);
        fputs("</h1><p>",f);
        text(f,p->start_message);
        fputs("</p>",f);
    }
    if (blocked) customer(f,blocked,p);
    if (mac) {
        /* The same bit as in policy/nearby.c: an address the phone made up for this network. */
        bool made=mac[0]&2;
        fprintf(f,CUT "<div%s>",made ? " class=private" : "");
        say(f,p,W_MAC);
        fprintf(f,"<code>%02X:%02X:%02X:%02X:%02X:%02X</code><b>",mac[0],mac[1],mac[2],mac[3],mac[4],mac[5]);
        say(f,p,made ? W_MAC_PRIVATE : W_MAC_DEVICE);
        fputs("</b></div>",f);
    }
    if (*phone) {
        if (!mac) fputs(CUT,f);
        fputs("<section>",f);
        say(f,p,W_NUMBER);
        fputs("<strong>",f);
        text(f,p->support);
        fputs("</strong></section>",f);
    }
    fputs("</article>",f);
    if (*phone && *word(p,W_BTN_CALL)) {
        fprintf(f,"<a class=info href=\"tel:%s\">" PHONE,phone);
        say(f,p,W_BTN_CALL);
        fputs("</a>",f);
    }
    whatsapp(f,p,phone,blocked ? 'b' : 'n',false);
    go(f,p,"","/","",W_BTN_AGAIN);
    guest_code(f,p,guest);
    close_page(f);
    return fflush(f) || ferror(f) ? DB_ERROR : OK;
}

/* Nothing to pay and nothing to read twice: the words of the portal itself. */
int portal_render_note(FILE *f,const PortalPrefs *p,enum Word title,enum Word words)
{
    if (!f || !title || !words) return BAD_INPUT;
    open_page(f,p,title,"","main{padding-top:24px}h1{font-size:22px}",NULL,W_NONE,0);
    fputs("<article>",f);
    heads(f,p,title,words);
    fputs("</article>",f);
    go(f,p,"","/","",W_BTN_OPEN);
    close_page(f);
    return fflush(f) || ferror(f) ? DB_ERROR : OK;
}
