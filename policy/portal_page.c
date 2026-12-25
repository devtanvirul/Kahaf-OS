#include "portal_settings.h"
#include "payment_note.h"
#include <inttypes.h>
#include <string.h>

#define WAVES "<path d='M2 8.8a15 15 0 0 1 20 0M5 12.9a10 10 0 0 1 14 0M8.5 16.4a5 5 0 0 1 7 0M12 20h.01'/>"
#define PHONE "<svg viewBox='0 0 24 24' aria-hidden=true><path d='M8 3H4a1 1 0 0 0-1 1c0 9.4 7.6 17 17 17a1 1 0 0 0 1-1v-4l-5-2-2 2.5" \
    "A14 14 0 0 1 7.500 10L10 8z'/></svg>"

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

/* One look for every page. Small, because phones show some of these pages in a
 * little window over the connection check. Nothing is loaded. */
static void open_page(FILE *f,const char *title,const char *brand,const char *head,const char *style)
{
    fprintf(f,"<!doctype html><html lang=bn><meta charset=utf-8>"
          "<meta name=viewport content='width=device-width, initial-scale=1'>%s<title>",head);
    text(f,title);
    fputs("</title><style>*{box-sizing:border-box}"
          "body{margin:0;padding:max(16px,5vh) 16px 20px;background:#f3f4f6;color:#1b2433;"
          "font:14px/1.65 system-ui,'Noto Sans Bengali',sans-serif;-webkit-text-size-adjust:100%}"
          "main{max-width:400px;margin:0 auto;padding:0 20px 20px;overflow:hidden;background:#fff;border:1px solid #e4e7ec;"
          "border-radius:18px;box-shadow:0 1px 2px #1018280a,0 12px 32px -12px #1018281f;overflow-wrap:anywhere}"
          "header{position:relative;display:flex;align-items:center;gap:10px;min-height:60px;margin:0 -20px 20px;padding:10px 20px;"
          "border-bottom:1px solid #eceef2;font-size:15px;font-weight:650;line-height:1.35}"
          "header>svg{flex:none;width:34px;height:34px;padding:7px;border-radius:10px;background:#be3216;color:#fff}"
          "header>span{flex:1;min-width:0}"
          "svg{fill:none;stroke:currentColor;stroke-width:2;stroke-linecap:round;stroke-linejoin:round}"
          "h1{margin:0 0 6px;font-size:18px;font-weight:700;line-height:1.45;text-wrap:balance}"
          "main>p{margin:0;color:#566074;white-space:pre-wrap}"
          "main>a,button,summary{display:flex;align-items:center;justify-content:center;gap:8px;width:100%;min-height:46px;"
          "margin-top:10px;padding:8px 14px;border:1px solid #d5dae2;border-radius:12px;background:#fff;color:#1b2433;font:inherit;"
          "font-weight:600;line-height:1.4;text-align:center;text-decoration:none;cursor:pointer}"
          "main>a:active,button:active,summary:active{filter:brightness(.95)}"
          ":focus-visible{outline:2px solid #be3216;outline-offset:2px}"
          "main>a>svg{flex:none;width:17px;height:17px;color:#18794e}"
          "footer{margin-top:16px;text-align:center;font-size:12px;color:#667085}footer a{color:inherit;font-weight:600}",f);
    fprintf(f,"%s</style><main>",style);
    if (!brand) return;
    fputs("<header><svg viewBox='0 0 24 24' aria-hidden=true>" WAVES "</svg><span>",f);
    text(f,brand);
    fputs("</span>",f);
}

static void close_page(FILE *f)
{
    fputs("</main><footer>Developed by <a href=\"https://devtanvirul.com/\" rel=\"noopener noreferrer\">devtanvirul.com</a>"
          "</footer></html>",f);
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
    char head[256],timer[640]="";
    snprintf(head,sizeof head,"<meta http-equiv=Content-Security-Policy content=\"default-src 'none'; "
             "style-src 'unsafe-inline'; form-action %s; base-uri 'none'\"><meta name=referrer content=%s>",
             token ? "'self'" : "'none'",token ? "same-origin" : "no-referrer");
    /* The line under the header runs out with the seconds. */
    if (view==PAGE_TIMED) snprintf(timer,sizeof timer,
        "div{flex:none;font-size:12px;font-weight:400;color:#667085}u{display:inline-block;height:1.35em;overflow:hidden;"
        "vertical-align:bottom;text-decoration:none;font-weight:700;color:#1b2433}"
        "i{display:block;font-style:normal;text-align:right;animation:n %ds steps(%d) forwards}"
        "s{position:absolute;left:0;right:0;bottom:-1px;height:2px;background:#be3216;transform-origin:left;"
        "animation:s %ds linear forwards}@keyframes n{to{transform:translateY(-%.4f%%)}}"
        "@keyframes s{to{transform:scaleX(0)}}",p->seconds-1,p->seconds-1,p->seconds,
        100.0*(p->seconds-1)/p->seconds);
    char style[2048];
    snprintf(style,sizeof style,
          "section{display:flex;align-items:center;justify-content:space-between;gap:12px;margin-top:18px;padding:11px 14px;"
          "border:1px solid #f0dfd3;border-radius:12px 12px 0 0;background:#fdf6f1;font-weight:600}"
          "strong{font-size:20px;line-height:1.4;color:#a92c13;font-variant-numeric:tabular-nums}"
          "dl{display:grid;grid-template-columns:auto minmax(0,1fr);margin:0 0 16px;border:1px solid #e4e7ec;border-top:0;"
          "border-radius:0 0 12px 12px;font-size:13px}dt,dd{margin:0;padding:8px 14px}dt{color:#667085}"
          "dd{padding-left:0;text-align:right;font-weight:600}dd~dt,dd~dd{border-top:1px solid #eff1f4}"
          "summary,.info{border-color:#be3216!important;background:#be3216!important;color:#fff!important}"
          "summary{list-style:none}summary::-webkit-details-marker{display:none}"
          "details[open]{margin-top:10px;border:1px solid #e4e7ec;border-radius:12px}"
          "[open] summary{justify-content:flex-start;min-height:0;margin:0;padding:11px 14px 0;border:0;"
          "background:none!important;color:inherit!important}"
          "details p{margin:0;padding:4px 14px 12px;color:#566074;white-space:pre-wrap}form{margin:0}%s",timer);
    open_page(f,p->brand,p->brand,head,style);
    if (view==PAGE_TIMED) countdown(f,p->seconds);
    fputs("</header><h1>",f);
    fill(f,title,n,date);
    fputs("</h1><p>",f);
    fill(f,message,n,date);
    fprintf(f,"</p><section>মাসিক বিল<strong>৳%" PRId64 "</strong></section><dl><dt>গ্রাহক</dt><dd>",n->fee);
    text(f,n->name);
    if (p->show_phone && *n->phone) { fputs("</dd><dt>মোবাইল</dt><dd>",f); text(f,n->phone); }
    fprintf(f,"</dd><dt>জমা আছে</dt><dd>৳%" PRId64 "</dd><dt>%s</dt><dd>%s</dd></dl>",n->credit,
            grace ? "শেষ সময়" : "মেয়াদ শেষ",date);
    if (view==PAGE_TIMED) {
        /* Reading takes longer than the countdown, so the details open on a page that stays. */
        fputs("<a class=info href=/bill>বিল পরিশোধের তথ্য</a>",f);
    } else {
        fprintf(f,"<details%s><summary>বিল পরিশোধের তথ্য</summary><p>",button ? " open" : "");
        fill(f,*p->contact ? p->contact : "বিল পরিশোধের জন্য নেটওয়ার্ক অ্যাডমিনের সঙ্গে যোগাযোগ করুন।",n,date);
        fputs("</p></details>",f);
    }
    if (*phone) {
        fprintf(f,"<a href=\"tel:%s\">" PHONE "<span>যোগাযোগ করুন · ",phone);
        text(f,p->support);
        fputs("</span></a>",f);
    }
    if (button) {
        if (token) acknowledge(f,token);
        else fputs(CLOSE_LINK,f);
    }
    close_page(f);
    return fflush(f) || ferror(f) ? DB_ERROR : OK;
}

/* The same place for the sign and the words on every page without a bill. */
#define CENTERED "main{text-align:center}header{text-align:left}" \
    ".state{display:block;width:64px;height:64px;margin:4px auto 14px;padding:17px;border-radius:50%%;" \
    "background:%s;color:%s}"

int portal_render_done(FILE *f,const PortalPrefs *p,bool bill)
{
    if (!f || !p || !portal_valid(p)) return BAD_INPUT;
    char style[512];
    snprintf(style,sizeof style,CENTERED "h1{margin:0 0 8px;font-size:17px}main>a{margin-top:14px}","#e7f5ed","#18794e");
    open_page(f,p->brand,p->brand,"",style);
    fprintf(f,"</header><svg class=state viewBox='0 0 24 24' aria-hidden=true>" WAVES "</svg>"
          "<h1>ইন্টারনেট চালু আছে, এই পাতাটি বন্ধ করতে পারেন।</h1>%s",
          bill ? "<a href=/bill>বিলের তথ্য দেখুন</a>" : "");
    close_page(f);
    return fflush(f) || ferror(f) ? DB_ERROR : OK;
}

int portal_render_off(FILE *f,const PortalPrefs *p,bool blocked,const uint8_t mac[6])
{
    char phone[17]={0},style[1536];
    if (!f || !p || !portal_valid(p) || (*p->support && !dial(p->support,phone))) return BAD_INPUT;
    snprintf(style,sizeof style,CENTERED
          "main>p{text-wrap:balance}div,section{margin-top:18px;padding:12px;border:1px solid #e4e7ec;border-radius:12px;"
          "background:#f9fafb;font-size:12.5px;color:#667085}div+section{margin-top:10px}"
          "code,strong{display:block;font-size:17px;line-height:1.6;font-weight:700;color:#1b2433;white-space:nowrap}"
          "code{font-family:ui-monospace,Menlo,monospace;font-size:16px}"
          "b{display:inline-block;margin-top:4px;padding:1px 10px;border-radius:99px;background:#e7f5ed;color:#146c43;"
          "font-size:11.5px;font-weight:600}.private b{background:#fdf0dc;color:#8a4b00}"
          "section+a{border-color:#18794e;background:#18794e;color:#fff}section+a>svg{color:#fff}","#fdecea","#d92d20");
    open_page(f,p->brand,p->brand,"",style);
    fputs("</header><svg class=state viewBox='0 0 24 24' aria-hidden=true>" WAVES
          "<path stroke=#fdecea stroke-width=6 d='M4 4l16 16'/><path d='M3 3l18 18'/></svg><h1>",f);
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
        fprintf(f,"</strong></section><a href=\"tel:%s\">" PHONE "কল করুন</a>",phone);
    }
    fputs("<a href=/>আবার দেখুন</a>",f);
    close_page(f);
    return fflush(f) || ferror(f) ? DB_ERROR : OK;
}

/* Nothing to pay and nothing to read twice: the words of the portal itself. */
int portal_render_note(FILE *f,const char *title,const char *words)
{
    if (!f || !title || !words) return BAD_INPUT;
    open_page(f,title,NULL,"","main{padding-top:22px;text-align:center}h1{font-size:17px}main>a{margin-top:16px}");
    fputs("<h1>",f);
    text(f,title);
    fputs("</h1><p>",f);
    text(f,words);
    fputs("</p><a href=/>আবার খুলুন</a>",f);
    close_page(f);
    return fflush(f) || ferror(f) ? DB_ERROR : OK;
}
