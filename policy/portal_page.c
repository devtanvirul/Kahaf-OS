#include "portal_settings.h"
#include "payment_note.h"
#include <inttypes.h>
#include <string.h>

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
        else if (!strncmp(s,"{bill}",6)) { fprintf(f,"৳%" PRId64,n->fee); s+=6; }
        else if (!strncmp(s,"{date}",6)) { text(f,date); s+=6; }
        else escape(f,*s++);
    }
}

int portal_render(FILE *f,const Notice *n,const PortalPrefs *p)
{
    return portal_render_page(f,n,p,PAGE_PREVIEW,NULL);
}

/* No script: the numbers are one column that moves up by a line each second. */
static void countdown(FILE *f,int seconds)
{
    fputs("<div role=timer aria-label=\"",f);
    bengali(f,seconds);
    fputs(" সেকেন্ড পরে বন্ধ হবে\"><u><i>",f);
    for (int i=seconds;i;i--) { bengali(f,i); if (i>1) fputs("<br>",f); }
    fputs("</i></u> সেকেন্ড পরে বন্ধ হবে<s></s></div>",f);
}

#define CLOSE_LINK "<a class=ok href=/done>বুঝেছি</a>"
static void acknowledge(FILE *f,const char *token)
{
    fprintf(f,"<form method=post action=/ack><input type=hidden name=token value=%s>"
              "<button type=submit>বুঝেছি</button></form>",token);
}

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
    if (!grace && view==PAGE_TIMED) return BAD_INPUT;
    bool button=grace && view!=PAGE_PREVIEW;
    fprintf(f,"<!doctype html><html lang=bn><meta charset=utf-8>"
          "<meta name=viewport content='width=device-width, initial-scale=1'>"
          "<meta http-equiv=Content-Security-Policy content=\"default-src 'none'; "
          "style-src 'unsafe-inline'; form-action %s; base-uri 'none'\">"
          "<meta name=referrer content=%s><title>",
          token ? "'self'" : "'none'",token ? "same-origin" : "no-referrer");
    text(f,p->brand);
    fputs("</title><style>body{background:#f6f7f9;color:#172032;font:17px/1.6 system-ui;margin:0;padding:16px}"
          "main{margin:6vh auto;max-width:420px;background:white;padding:22px;border-radius:20px;"
          "overflow-wrap:anywhere;box-shadow:0 6px 24px #1620310c}h1{font-size:24px;line-height:1.35}"
          "header{font-weight:750;color:#b53212}section{background:#fff3df;padding:14px;border-radius:12px}"
          "strong{font-size:26px;display:block}summary,a{display:block;background:#be3216;color:white;"
          "padding:12px;text-align:center;border-radius:12px;cursor:pointer;text-decoration:none}"
          "a{margin-top:12px;color:#173626;background:#dff5e7}main>p,details p{white-space:pre-wrap}"
          ,f);
    if (button) fputs("button,.ok{width:100%;box-sizing:border-box;margin-top:12px;padding:12px;border:0;border-radius:12px;"
                      "font:inherit;color:white;background:#172032;cursor:pointer}",f);
    if (view==PAGE_TIMED) fprintf(f,"main{margin:2vh auto}h1{margin:12px 0}.info{color:white;background:#be3216}"
        "div{float:right;font-size:14px;color:#475067}u{display:inline-block;height:1.6em;overflow:hidden;"
        "vertical-align:bottom;text-decoration:none;font-weight:700;color:#172032}"
        "i{display:block;font-style:normal;text-align:right;animation:n %ds steps(%d) forwards}"
        "s{display:block;height:4px;border-radius:4px;background:#be3216;transform-origin:left;"
        "animation:s %ds linear forwards}@keyframes n{to{transform:translateY(-%.4f%%)}}"
        "@keyframes s{to{transform:scaleX(0)}}",p->seconds-1,p->seconds-1,p->seconds,
        100.0*(p->seconds-1)/p->seconds);
    fputs("</style><main>",f);
    if (view==PAGE_TIMED) countdown(f,p->seconds);
    fputs("<header>",f);
    text(f,p->brand);
    fputs("</header><h1>",f);
    fill(f,title,n,date);
    fputs("</h1><p>",f);
    fill(f,message,n,date);
    fprintf(f,"</p><section>মাসিক বিল<strong>৳%" PRId64 "</strong></section><p>গ্রাহক · ",n->fee);
    text(f,n->name);
    if (p->show_phone && *n->phone) { fputs("<br>মোবাইল · ",f); text(f,n->phone); }
    fprintf(f,"<br>জমা আছে · ৳%" PRId64 "<br>%s · %s</p>",n->credit,
            grace ? "শেষ সময়" : "মেয়াদ শেষ",date);
    if (view==PAGE_TIMED) {
        /* Reading takes longer than the countdown, so the details open on a page that stays. */
        if (token) acknowledge(f,token);
        else fputs(CLOSE_LINK,f);
        fputs("<a class=info href=/bill>বিল পরিশোধের তথ্য</a>",f);
    } else {
        fprintf(f,"<details%s><summary>বিল পরিশোধের তথ্য</summary><p>",button ? " open" : "");
        fill(f,*p->contact ? p->contact : "বিল পরিশোধের জন্য নেটওয়ার্ক অ্যাডমিনের সঙ্গে যোগাযোগ করুন।",n,date);
        fputs("</p></details>",f);
    }
    if (*phone) {
        fprintf(f,"<a href=\"tel:%s\">যোগাযোগ করুন · ",phone);
        text(f,p->support);
        fputs("</a>",f);
    }
    if (button && view!=PAGE_TIMED) {
        if (token) acknowledge(f,token);
        else fputs(CLOSE_LINK,f);
    }
    fputs("</main></html>",f);
    return fflush(f) || ferror(f) ? DB_ERROR : OK;
}

int portal_render_done(FILE *f,const PortalPrefs *p,bool bill)
{
    if (!f || !p || !portal_valid(p)) return BAD_INPUT;
    fputs("<!doctype html><html lang=bn><meta charset=utf-8>"
          "<meta name=viewport content='width=device-width, initial-scale=1'><title>",f);
    text(f,p->brand);
    fputs("</title><style>body{background:linear-gradient(#e3f5ea,#f6f7f9 340px) no-repeat #f6f7f9;color:#172032;"
          "font:17px/1.6 system-ui;margin:0;padding:16px}"
          "main{margin:5vh auto;max-width:420px;box-sizing:border-box;background:white;padding:26px 22px 22px;"
          "border-radius:24px;text-align:center;overflow-wrap:anywhere;box-shadow:0 10px 34px #0f4d2f17}"
          "header{font-weight:750;color:#b53212}"
          "svg{display:block;margin:22px auto;width:64px;height:64px;padding:26px;border-radius:50%;"
          "background:#e8f6ee;box-shadow:0 0 0 10px #f4fbf7;fill:none;stroke:#18794e;stroke-width:2;stroke-linecap:round}"
          "h1{font-size:23px;line-height:1.45;margin:0;text-wrap:balance}"
          "a{display:block;margin-top:20px;padding:13px;border-radius:14px;color:#173626;background:#dff5e7;"
          "text-decoration:none}</style><main><header>",f);
    text(f,p->brand);
    fprintf(f,"</header><svg viewBox='0 0 24 24' aria-hidden=true><path d='M2 8.8a15 15 0 0 1 20 0M5 12.9a10 10 0 0 1 14 0"
          "M8.5 16.4a5 5 0 0 1 7 0M12 20h.01'/></svg>"
          "<h1>ইন্টারনেট চালু আছে, এই পাতাটি বন্ধ করতে পারেন।</h1>%s</main></html>",
          bill ? "<a href=/bill>বিলের তথ্য দেখুন</a>" : "");
    return fflush(f) || ferror(f) ? DB_ERROR : OK;
}

/* The icon is part of the page, so nothing is loaded and no script runs. */
int portal_render_off(FILE *f,const PortalPrefs *p,bool blocked,const uint8_t mac[6])
{
    char phone[17]={0};
    if (!f || !p || !portal_valid(p) || (*p->support && !dial(p->support,phone))) return BAD_INPUT;
    fputs("<!doctype html><html lang=bn><meta charset=utf-8>"
          "<meta name=viewport content='width=device-width, initial-scale=1'><title>",f);
    text(f,p->brand);
    fputs("</title><style>body{background:linear-gradient(#fde8e6,#f6f7f9 340px) no-repeat #f6f7f9;color:#172032;"
          "font:17px/1.6 system-ui;margin:0;padding:16px}"
          "main{margin:5vh auto;max-width:420px;box-sizing:border-box;background:white;padding:26px 22px 22px;"
          "border-radius:24px;text-align:center;overflow-wrap:anywhere;box-shadow:0 10px 34px #8a1c1217}"
          "header{font-weight:750;color:#b53212}"
          "svg{display:block;margin:22px auto;width:64px;height:64px;padding:26px;border-radius:50%;"
          "background:#fdeceb;box-shadow:0 0 0 10px #fef6f5;fill:none;stroke:#d92d20;stroke-width:2;"
          "stroke-linecap:round}"
          "h1,p{text-wrap:balance}h1{font-size:25px;line-height:1.4;margin:0 0 8px}p{margin:0;color:#475067;white-space:pre-wrap}"
          "section{margin-top:20px;padding:14px;border-radius:16px;background:#f6f7f9;color:#475067;font-size:15px}"
          "strong{display:block;font-size:25px;line-height:1.4;color:#172032}"
          "a{display:block;margin-top:12px;padding:13px;border-radius:14px;color:#173626;background:#dff5e7;"
          "text-decoration:none}"
          "div{margin-top:20px;padding:14px 8px;border-radius:16px;background:#e8f6ee;color:#475067;font-size:14px}"
          "code{display:block;margin:2px 0 8px;font:700 20px/1.4 ui-monospace,Menlo,monospace;white-space:nowrap;"
          "color:#172032}b{display:inline-block;padding:2px 12px;border-radius:99px;background:#18794e;color:white;"
          "font-size:13px}.private{background:#fff3df}.private b{background:#8a4b00}"
          "section+a{color:white;background:#18794e;font-weight:650}</style><main><header>",f);
    text(f,p->brand);
    fputs("</header><svg viewBox='0 0 24 24' aria-hidden=true><path d='M2 8.8a15 15 0 0 1 20 0M5 12.9a10 10 0 0 1 14 0"
          "M8.5 16.4a5 5 0 0 1 7 0M12 20h.01'/><path stroke=#fdeceb stroke-width=6 d='M4 4l16 16'/><path d='M3 3l18 18'/>"
          "</svg><h1>",f);
    text(f,blocked ? "সংযোগ বন্ধ আছে" : p->start_title);
    fputs("</h1><p>",f);
    text(f,blocked ? "সংযোগ চালু করতে অ্যাডমিনের সঙ্গে যোগাযোগ করুন।" : p->start_message);
    fputs("</p>",f);
    if (mac) {
        /* The same bit as in policy/nearby.c: an address the phone made up for this network. */
        bool made=mac[0]&2;
        fprintf(f,"<div%s>আপনার ডিভাইসের MAC<code>%02X:%02X:%02X:%02X:%02X:%02X</code><b>%s MAC</b></div>",
            made ? " class=private" : "",mac[0],mac[1],mac[2],mac[3],mac[4],mac[5],made ? "Private" : "Device");
    }
    if (*phone) {
        fputs("<section>যোগাযোগের নম্বর<strong>",f);
        text(f,p->support);
        fprintf(f,"</strong></section><a href=\"tel:%s\">কল করুন</a>",phone);
    }
    fputs("<a href=/>আবার দেখুন</a></main></html>",f);
    return fflush(f) || ferror(f) ? DB_ERROR : OK;
}
