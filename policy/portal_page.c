#include "portal_settings.h"
#include "payment_note.h"
#include "landscape.h"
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
/* The colour of a state: its word in the corner and the way of the boat. */
#define GOOD "em{color:#08734a}.trip i{background:#1fa971}"
#define WARN "em{color:#8a4a00}.trip i{background:#f0a31e}"
#define BAD "em{color:#b82436}"
/* A line where the ticket is torn off. */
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

/* One look for every page, the river in flat colours: the picture up to the top
 * edge, below it the bill as a boat ticket. Phones show some of these pages in a
 * little window over the connection check, so nothing is loaded: the picture is
 * part of the page. chip is the sign and the word in the corner, or NULL. */
static void open_page(FILE *f,const char *title,const char *brand,const char *head,const char *style,const char *sign,const char *chip)
{
    /* The name of this system says nothing to a customer. An own name is shown. */
    bool own=brand && strcmp(brand,"Kahaf OS");
    if (brand && !own && title==brand) title="ইন্টারনেট";
    fprintf(f,"<!doctype html><html lang=bn><meta charset=utf-8>"
          "<meta name=viewport content='width=device-width, initial-scale=1'>%s<title>",head);
    text(f,title);
    fputs("</title><style>*{box-sizing:border-box}"
          "body{margin:0;overflow-x:hidden;background:var(--deep);color:#0b2239;"
          "font:16px/1.6 Inter,system-ui,'Noto Sans Bengali',sans-serif;-webkit-text-size-adjust:100%}"
          "main{max-width:430px;margin:0 auto;padding:0 14px 24px;overflow-wrap:anywhere}"
          "header{position:relative;isolation:isolate;display:flex;align-items:flex-start;justify-content:space-between;gap:12px;height:252px;"
          "padding:16px 4px;color:var(--on);font-size:21px;font-weight:750;line-height:1.35}"
          "header>.sky{position:absolute;z-index:-1;top:0;left:50%;width:100vw;height:350px;transform:translateX(-50%);stroke:none}"
          "header>span{min-width:0;padding-top:2px}"
          "em{display:flex;flex:none;align-items:center;gap:7px;min-height:34px;padding:4px 13px;border-radius:99px;background:#fff;"
          "font-size:14px;font-style:normal;font-weight:700}em svg{width:17px;height:17px;stroke-width:2.2}"
          "svg{flex:none;fill:none;stroke:currentColor;stroke-width:1.9;stroke-linecap:round;stroke-linejoin:round}"
          "article{position:relative;margin-bottom:12px;padding:22px 20px;border-radius:22px;background:#fff}"
          "h1{margin:0;font-size:26px;font-weight:750;line-height:1.3;letter-spacing:-.01em;text-wrap:balance}"
          "h1+p{margin:6px 0 0;color:#3d5165;white-space:pre-wrap;text-wrap:pretty}"
          "hr{position:relative;height:0;margin:20px 4px;border:0;border-top:3px dotted #b9c8d3;overflow:visible}"
          "hr:before,hr:after{content:'';position:absolute;top:-14px;left:-37px;width:26px;height:26px;border-radius:50%;background:var(--deep)}"
          "hr:after{left:auto;right:-37px}"
          "main>a,button,summary{display:flex;align-items:center;justify-content:center;gap:9px;width:100%;min-height:54px;"
          "margin-top:10px;padding:10px 16px;border:2px solid #ffffff80;border-radius:15px;background:none;color:#fff;font:inherit;"
          "font-size:17px;font-weight:680;line-height:1.35;text-align:center;text-decoration:none;cursor:pointer}"
          "main>.info,button,summary{border-color:#ff9347;background:#ff9347;color:#0b2239}"
          "main>a:active,button:active,summary:active{transform:scale(.98)}"
          ":focus-visible{outline:3px solid #7fd3e8;outline-offset:2px}"
          "main>a>svg,summary>svg{width:20px;height:20px}"
          "dl{display:grid;grid-template-columns:auto minmax(0,1fr);margin:0;font-size:15px}"
          "dt,dd{margin:0;padding:9px 0;border-top:1px solid #dbe5eb;color:#3d5165}"
          "dt:first-child,dt:first-child+dd{border:0}"
          "dd{padding-left:14px;text-align:right;font-weight:650;color:#0b2239}"
          "footer{padding-top:22px;text-align:center;font-size:14px;color:#e3ecf3}footer a{color:inherit;text-decoration:none}",f);
    /* One colour set per response. No client script or extra request. */
    time_t now=time(NULL);
    int hour=now<0 ? 0 : (int)((now/3600+6)%24);
    fprintf(f,"%s%s</style><main>",river_palette(hour),style);
    if (!brand) return;
    fputs("<header>",f);
    for (size_t i=0;i<sizeof landscape/sizeof *landscape;i++) fputs(landscape[i],f);
    fputs("<span>",f);
    if (own) text(f,brand);
    fputs("</span>",f);
    if (chip) fprintf(f,"<em>%s%s</em>",sign,chip);
}

static void close_page(FILE *f)
{
    fputs("<footer>Developed by <b>Tanvirul Islam</b><br><a href=\"https://devtanvirul.com/\" rel=\"noopener noreferrer\">devtanvirul.com</a>"
          "</footer></main></html>",f);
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
static void whatsapp(FILE *f,const PortalPrefs *p,const char *phone)
{
    if (!p->qr || !(p->qr->open&OPEN_ON) || !(p->qr->open&OPEN_WHATSAPP)) return;
    if (*phone=='+') phone++;
    bool local=strlen(phone)==11 && !strncmp(phone,"01",2);
    if (!local && (strlen(phone)<11 || *phone=='0')) return;
    fprintf(f,"<a href=\"whatsapp://send?phone=%s%s\">" CHAT "WhatsApp-এ লিখুন</a>",local ? "88" : "",phone);
}

static void call(FILE *f,const PortalPrefs *p,const char *phone)
{
    if (!*phone) return;
    fprintf(f,"<a href=\"tel:%s\">" PHONE "<span>কল করুন · ",phone);
    text(f,p->support);
    fputs("</span></a>",f);
}

static const char *bill_name(const Notice *n)
{
    return n->bill==n->fee && !n->months ? "মাসিক বিল" : "মোট বিল";
}

/* The word in the corner: how many months are due, as long as the internet is on. */
static const char *chip(const Notice *n,char out[48])
{
    if (n->access!=ALLOW_GRACE) return "মেয়াদ শেষ";
    if (!n->months) return "অতিরিক্ত সময়";
    char digits[12],*to=out;
    snprintf(digits,sizeof digits,"%d",n->months);
    for (const char *c=digits;*c;c++) to+=snprintf(to,4,"\xe0\xa7%c",0xa6+*c-'0');
    snprintf(to,(size_t)(out+48-to)," মাস বাকি");
    return out;
}

/* A customer who pays next month: fixed words, because the texts of the owner
 * speak about one bill and its date. */
static void later(FILE *f,const Notice *n,const char *date)
{
    if (n->access!=ALLOW_GRACE) {
        fputs("ইন্টারনেটের মেয়াদ শেষ</h1><p>",f);
        bengali(f,n->months);
        fputs(" মাসের বিল দিলে সংযোগ আবার চালু হবে।",f);
        return;
    }
    fputs("আপনার ",f);
    bengali(f,n->months);
    fputs(" মাসের বিল বাকি</h1><p>",f);
    if (n->left>3) { fprintf(f,"%s তারিখের মধ্যে বিল পরিশোধ করুন।",date); return; }
    if (n->left) { fputs("আগামী ",f); bengali(f,n->left); fputs(" দিনের মধ্যে",f); }
    else fputs("আজকের মধ্যে",f);
    fputs(" বিল দিলে সংযোগ চালু থাকবে।",f);
}

enum { MONTH_ROWS=12 };
static void months(FILE *f,const Notice *n)
{
    int rows=n->months>MONTH_ROWS ? MONTH_ROWS-1 : n->months;
    for (int i=1;i<=rows;i++) {
        int from,to;
        billing_month(&n->plan,i,&from,&to);
        fprintf(f,"</dd><dt>%02d/%02d থেকে %02d/%02d</dt><dd>৳%" PRId64,from%100,from/100%100,to%100,to/100%100,n->fee);
    }
    if (rows==n->months) return;
    fputs("</dd><dt>আরও ",f);
    bengali(f,n->months-rows);
    fprintf(f," মাস</dt><dd>৳%" PRId64,(n->months-rows)*n->fee);
}

static void pay(FILE *f,const Notice *n,const PortalPrefs *p,bool link)
{
    const PayQr *q=p->qr;
    fprintf(f,CUT "<div class=pay><div class=amt><span>%s</span><strong>৳%" PRId64 "</strong></div>",
            bill_name(n),n->bill);
    modules(f,q);
    if (*q->name) { fputs("<div class=to>প্রাপক: <b>",f); text(f,q->name); fputs("</b></div>",f); }
    fprintf(f,"</div>" CUT "<ol><li><b>এই পাতার স্ক্রিনশট নিন</b><br>অন্য ফোন থাকলে সরাসরি স্ক্যান করুন।</li>"
            "<li><b>বিকাশ, নগদ বা যেকোনো ব্যাংকের অ্যাপে QR স্ক্যান খুলুন</b><br>গ্যালারি থেকে স্ক্রিনশটটি বেছে নিন।</li>"
            "<li><b>৳%" PRId64 " লিখে টাকা পাঠান</b><br>আগে প্রাপকের নাম মিলিয়ে নিন।</li></ol>",n->bill);
    fputs("</article>",f);
    if (link) fputs("<a class=info href=/paid>" TICK "টাকা পাঠিয়েছি</a>",f);
}

/* The bill in large figures. */
#define BILL ".amt,section{display:flex;flex-wrap:wrap;align-items:flex-end;justify-content:space-between;gap:0 12px;font-weight:650}" \
    "strong{font-size:56px;font-weight:780;line-height:1.05;letter-spacing:-.04em;font-variant-numeric:tabular-nums}"

#define PAY_STYLE ".qr{display:block;width:100%%;max-width:%dpx;margin:16px auto 8px;stroke:#000;stroke-width:1;stroke-linecap:butt;shape-rendering:crispEdges}" \
    ".to{text-align:center}ol{margin:0;padding:0;font-size:15px;line-height:1.5;color:#3d5165;" \
    "list-style:none;counter-reset:n}li{position:relative;padding-left:42px;counter-increment:n}li+li{margin-top:14px}" \
    "li:before{content:counter(n,bengali);position:absolute;left:0;top:0;width:30px;height:30px;border-radius:50%%;background:var(--deep);color:#fff;" \
    "font-weight:700;line-height:30px;text-align:center}li b{font-size:16px;color:#0b2239}" \
    "summary{border-color:#ffffff80;background:none;color:#fff}details dl{margin-top:10px;padding:8px 20px;border-radius:18px;background:#fff}" \
    ".open{padding:16px 0 4px;font-weight:600;text-align:center;color:#fff}" \
    ".open i{display:inline-block;margin:6px 4px 0;padding:2px 13px;border:1.5px solid #ffffff80;border-radius:99px;font-style:normal}"

/* The boat on its way to the last day. */
static void trip(FILE *f,int gone,int left,const char *words,const char *date)
{
    if (left<0 || gone<0 || gone+left<1) return;
    fprintf(f,"<div class=trip><p style=padding-left:%d%%>" BOAT "</p><u><i style=width:%d%%></i></u><b>",
            gone*89/(gone+left),gone*100/(gone+left));
    if (left) { fputs("আর ",f); bengali(f,left); fputs(" দিন বাকি",f); }
    else fputs("আজই শেষ দিন",f);
    fprintf(f,"</b><span>%s %s</span></div>",words,date);
}
/* The month of an active customer: the plan runs for about 30 days. */
static void month(FILE *f,const Notice *n)
{
    char date[32];
    if (!n->fee || !n->end || n->left<0) return;
    day(date,n->end);
    trip(f,n->left<30 ? 30-n->left : 0,n->left,"মেয়াদ",date);
}
#define TRIP_WITH(all) ".trip{display:flex;flex-wrap:wrap;justify-content:space-between;margin-top:14px;font-size:14px;color:#3d5165}.trip b{color:#0b2239}" \
    ".trip p,.trip u{flex:0 0 " all ";height:28px;margin:0}.trip svg{display:block;width:36px;height:28px;stroke:none}" \
    ".trip u{height:6px;margin-bottom:5px;overflow:hidden;border-radius:3px;background:#dcebf0}.trip i{display:block;height:" all "}"
#define TRIP TRIP_WITH("100%%")
#define TRIP_PLAIN TRIP_WITH("100%")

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
        "header div{position:relative;flex:none;padding:6px 13px 8px;border-radius:12px;overflow:hidden;background:#fff;font-size:14px;font-weight:600;color:#8a4a00}"
        "div u{display:inline-block;height:1.35em;overflow:hidden;"
        "vertical-align:bottom;text-decoration:none;font-weight:750}"
        "div u i{display:block;font-style:normal;text-align:right;animation:n %ds steps(%d) forwards}"
        "s{position:absolute;left:0;right:0;bottom:0;height:4px;background:#ff9347;transform-origin:left;"
        "animation:s %ds linear forwards}@keyframes n{to{transform:translateY(-%.4f%%)}}"
        "@keyframes s{to{transform:scaleX(0)}}",p->seconds-1,p->seconds-1,p->seconds,
        100.0*(p->seconds-1)/p->seconds);
    bool pays=portal_pays(p,n->access) && view!=PAGE_TIMED && view!=PAGE_BRIEF;
    char style[4096],code[2048]="",corner[48];
    /* A code with many modules needs more room for the camera. */
    if (pays) snprintf(code,sizeof code,PAY_STYLE,p->qr->side>45 ? 290 : 236);
    snprintf(style,sizeof style,"%s" BILL TRIP
          "summary{list-style:none}summary::-webkit-details-marker{display:none}"
          "details p{margin:0;padding:12px 6px 4px;color:#fff;white-space:pre-wrap}form{margin:0}%s%s",
          grace ? WARN : BAD,timer,code);
    open_page(f,p->brand,p->brand,head,style,grace ? SIGN(CLOCK) : SIGN(LOCK),view==PAGE_TIMED ? NULL : chip(n,corner));
    if (view==PAGE_TIMED) countdown(f,p->seconds);
    fputs("</header><article><h1>",f);
    if (n->months) later(f,n,date);
    else {
        fill(f,title,n,date);
        fputs("</h1><p>",f);
        fill(f,message,n,date);
    }
    fputs("</p>",f);
    if (grace) trip(f,n->days,n->left,"শেষ সময়",date);
    if (pays) {
        pay(f,n,p,view==PAGE_OPEN && !n->spent);
        fputs("<details><summary>বিলের হিসাব দেখুন</summary><dl><dt>গ্রাহক</dt><dd>",f);
    } else fprintf(f,CUT "<section>%s<strong>৳%" PRId64 "</strong></section>" CUT "<dl><dt>গ্রাহক</dt><dd>",
            bill_name(n),n->bill);
    text(f,n->name);
    if (p->show_phone && *n->phone) { fputs("</dd><dt>মোবাইল</dt><dd>",f); text(f,n->phone); }
    if (n->months) months(f,n);
    else if (n->bill!=n->fee) fprintf(f,"</dd><dt>মাসিক বিল</dt><dd>৳%" PRId64,n->fee);
    if (n->extra) {
        fputs("</dd><dt>বাড়তি ",f);
        bengali(f,n->extra_days);
        fprintf(f," দিনের বিল</dt><dd>৳%" PRId64,n->extra);
    }
    if (!n->months || n->credit) fprintf(f,"</dd><dt>জমা আছে</dt><dd>৳%" PRId64,n->credit);
    fprintf(f,"</dd><dt>%s</dt><dd>%s</dd></dl>",n->months ? (grace ? "বিল দেওয়ার শেষ তারিখ" : "মেয়াদ ছিল") :
            grace ? "শেষ সময়" : "মেয়াদ শেষ",date);
    if (!pays) fputs("</article>",f);
    if (view==PAGE_TIMED || view==PAGE_BRIEF) {
        /* Reading takes longer than the countdown, so the details open on a page that stays. */
        fputs(portal_pays(p,n->access) ? "<a class=info href=/bill>" QR "QR দিয়ে বিল দিন</a>" :
              "<a class=info href=/bill>" WALLET "বিল পরিশোধের তথ্য</a>",f);
    } else if (pays) {
        if (*p->contact) { fputs("<p>",f); fill(f,p->contact,n,date); fputs("</p>",f); }
        fputs("</details>",f);
        static const struct { int bit; const char *name; } apps[]={{OPEN_BKASH,"বিকাশ"},{OPEN_NAGAD,"নগদ"},{OPEN_WHATSAPP,"WhatsApp লেখা"}};
        if (!grace && p->qr->open&OPEN_ON && p->qr->open&(OPEN_BKASH|OPEN_NAGAD|OPEN_WHATSAPP)) {
            fputs("<div class=open>মেয়াদ শেষেও এগুলো খোলা<br>",f);
            for (size_t i=0;i<3;i++) if (p->qr->open&apps[i].bit) fprintf(f,"<i>%s</i>",apps[i].name);
            fputs("</div>",f);
        }
        whatsapp(f,p,phone);
    } else {
        fprintf(f,"<details%s><summary>" WALLET "বিল পরিশোধের তথ্য</summary><p>",button ? " open" : "");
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

static void customer(FILE *f,const Notice *n,const PortalPrefs *p)
{
    if (!*n->name) return;
    fputs(CUT "<dl><dt>গ্রাহক</dt><dd>",f);
    text(f,n->name);
    if (p->show_phone && *n->phone) { fputs("</dd><dt>মোবাইল</dt><dd>",f); text(f,n->phone); }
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

int portal_render_tell(FILE *f,const Notice *n,const PortalPrefs *p,const Typed *typed,const char *why)
{
    if (!f || !n || !p || !portal_valid(p) || (n->access!=ALLOW_GRACE && n->access!=NOTICE_ONLY)) return BAD_INPUT;
    static const Typed none;
    char corner[48];
    if (!typed) typed=&none;
    open_page(f,p->brand,p->brand,"",BAD BILL
          "label{display:block;margin-top:16px;font-weight:650}"
          "input{display:block;width:100%;height:54px;margin-top:6px;padding:0 14px;border:2px solid #8ba0b1;border-radius:13px;"
          "background:#fff;color:#0b2239;font:600 18px Inter,system-ui,'Noto Sans Bengali',sans-serif}"
          "#last{font-family:ui-monospace,Menlo,monospace;letter-spacing:.3em}"
          "form b{display:block;margin-top:14px;padding:10px 14px;border-radius:12px;background:#fde4e7;color:#b82436;font-size:15px;line-height:1.5}"
          "button{margin-top:20px}",SIGN(LOCK),chip(n,corner));
    fprintf(f,"</header><article><h1>টাকা পাঠিয়েছেন?</h1><p>নিচের তিনটি ঘর পূরণ করে জমা দিন।</p>" CUT
          "<section>মোট বিল<strong>৳%" PRId64 "</strong></section><form method=post action=/paid>",n->bill);
    if (why) fprintf(f,"<b role=alert>%s</b>",why);
    fputs("<label for=name>আপনার নাম</label><input id=name name=name required maxlength=40 autocomplete=name",f);
    value(f,typed->name);
    fputs("><label for=amount>কত টাকা পাঠিয়েছেন</label><input id=amount name=amount required maxlength=10 inputmode=numeric autocomplete=off",f);
    value(f,typed->amount);
    fputs("><label for=last>যে নম্বর থেকে পাঠিয়েছেন, তার শেষ ৪টি সংখ্যা</label>"
          "<input id=last name=last required maxlength=16 inputmode=numeric autocomplete=off",f);
    value(f,typed->last);
    fputs("><button type=submit>জমা দিন</button></form></article><a href=/bill>QR আবার দেখুন</a>",f);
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
    static const char *const looks[]={WARN,GOOD,BAD},*const chips[]={"যাচাই চলছে","সক্রিয়","টাকা মেলেনি"},
        *const signs[]={SIGN(CLOCK),SIGN(OKAY),SIGN(LOCK)};
    char style[1024];
    snprintf(style,sizeof style,"%s%s",looks[view],view!=CLAIM_LOOKING ? TRIP_PLAIN :
          "ol{display:grid;grid-template-columns:repeat(3,1fr);margin:0;padding:0;list-style:none;text-align:center;font-size:14px;font-weight:650;line-height:1.35}"
          "li{position:relative;padding-top:44px}li:before{content:'';position:absolute;top:15px;left:-50%;width:100%;height:4px;background:#dcebf0}"
          "li:first-child:before{display:none}li:nth-child(2):before{background:#08734a}"
          "li svg{position:absolute;z-index:1;top:0;left:calc(50% - 17px);width:34px;height:34px;padding:7px;border-radius:50%;background:#dcebf0;"
          "color:#4a5f74;stroke-width:2.4}li:first-child svg{background:#08734a;color:#fff}li:nth-child(2) svg{background:#ff9347;color:#0b2239}");
    open_page(f,p->brand,p->brand,"",style,signs[view],chips[view]);
    fputs("</header><article>",f);
    if (view==CLAIM_FOUND) {
        fputs("<h1>বিল পরিশোধ হয়েছে</h1><p>ধন্যবাদ। আপনার ইন্টারনেট সংযোগ চালু আছে।</p>",f);
        month(f,n);
        fputs(CUT "<dl>",f);
        if (n->paid) fprintf(f,"<dt>জমা হয়েছে</dt><dd>৳%" PRId64 "</dd>",n->paid);
        fputs("<dt>বাকি</dt><dd>নেই",f);
        if (n->fee) fprintf(f,"</dd><dt>মেয়াদ</dt><dd>%02d/%02d/%04d",n->end%100,n->end/100%100,n->end/10000);
        fputs("</dd></dl></article>",f);
    } else {
        bool grace=n->access==ALLOW_GRACE,wait=view==CLAIM_LOOKING;
        fputs(!wait ? "<h1>টাকা পাওয়া যায়নি</h1><p>আপনার নামে এই টাকা এখনও মেলেনি। টাকা পাঠিয়ে থাকলে যোগাযোগ করুন।</p>" :
              grace ? "<h1>ধন্যবাদ, আমরা জেনেছি</h1><p>টাকা মিলিয়ে দেখা হচ্ছে। আপনার ইন্টারনেট চালুই আছে।</p>" :
              "<h1>ধন্যবাদ, আমরা জেনেছি</h1><p>টাকা মিলিয়ে দেখা হচ্ছে। টাকা মিললে ইন্টারনেট চালু হবে, পাতাটি নিজেই বদলাবে।</p>",f);
        /* What is done, what goes on now, and what follows. */
        if (wait) fputs(CUT "<ol><li>" TICK "আপনি জানিয়েছেন</li><li><svg viewBox='0 0 24 24' aria-hidden=true>" CLOCK "</svg>মিলিয়ে দেখা হচ্ছে</li>"
              "<li><svg viewBox='0 0 24 24' aria-hidden=true>" WAVES "</svg>ইন্টারনেট চালু</li></ol>",f);
        fputs(CUT "<dl><dt>নাম</dt><dd>",f);
        text(f,c->name);
        fprintf(f,"</dd><dt>পাঠিয়েছেন</dt><dd>৳%" PRId64 "</dd><dt>নম্বরের শেষ ৪ সংখ্যা</dt><dd>%s</dd><dt>জানানোর সময়</dt><dd>",c->amount,c->last);
        moment(f,c->at);
        fprintf(f,"</dd><dt>মোট বিল</dt><dd>৳%" PRId64 "</dd></dl></article>",n->bill);
        if (!wait && portal_pays(p,n->access)) fputs("<a class=info href=/bill>" QR "QR আবার দেখুন</a>",f);
        whatsapp(f,p,phone);
        call(f,p,phone);
        if (grace) fputs(CLOSE_LINK,f);
    }
    close_page(f);
    return fflush(f) || ferror(f) ? DB_ERROR : OK;
}

int portal_render_done(FILE *f,const PortalPrefs *p,bool bill)
{
    if (!f || !p || !portal_valid(p)) return BAD_INPUT;
    open_page(f,p->brand,p->brand,"",GOOD "h1{font-size:22px}",SIGN(OKAY),"চালু");
    fprintf(f,"</header><article>"
          "<h1>ইন্টারনেট চালু আছে, এই পাতাটি বন্ধ করতে পারেন।</h1></article>%s",
          bill ? "<a href=/bill>বিলের তথ্য দেখুন</a>" : "");
    close_page(f);
    return fflush(f) || ferror(f) ? DB_ERROR : OK;
}

/* The internet works and nothing is due. */
int portal_render_on(FILE *f,const Notice *n,const PortalPrefs *p,bool welcome)
{
    if (!f || !n || !p || n->access!=ALLOW || !portal_valid(p) || !panel_text(n->name,sizeof n->name,128) ||
        (p->show_phone && !panel_text(n->phone,sizeof n->phone,32))) return BAD_INPUT;
    open_page(f,p->brand,p->brand,"",GOOD TRIP_PLAIN,SIGN(OKAY),n->fee ? "সক্রিয়" : "ফ্রি");
    fputs("</header><article>",f);
    fputs(welcome ? "<h1>স্বাগতম! ইন্টারনেট চালু হয়েছে</h1><p>আপনার ডিভাইসটি যুক্ত হয়েছে। এই পাতাটি বন্ধ করতে পারেন।</p>" :
          "<h1>ইন্টারনেট চালু আছে</h1><p>অনুমোদিত ডিভাইসে কোনো পোর্টাল দেখানো হবে না।</p>",f);
    month(f,n);
    customer(f,n,p);
    fputs("</article>",f);
    close_page(f);
    return fflush(f) || ferror(f) ? DB_ERROR : OK;
}

/* A link to a page of its own, because this one opens itself again after a
 * while and would lose what somebody types. No script, so the router checks. */
static void guest_code(FILE *f,enum GuestView view)
{
    static const char *const wrong[]={
        [GUEST_WRONG]="কোডটি মেলেনি। আবার দেখে লিখুন।",
        [GUEST_FULL]="এই কোডে আর ডিভাইস যোগ করা যাবে না। অ্যাডমিনকে জানান।",
        [GUEST_WAIT]="অনেকবার ভুল কোড দেওয়া হয়েছে। ১০ মিনিট পরে আবার চেষ্টা করুন।"};
    if (view==GUEST_NONE) return;
    fputs("<a class=guest id=guest href=/guest#guest>" GIFT "আপনি কি গেস্ট?</a>",f);
    if (view==GUEST_LINK) return;
    fprintf(f,"<form method=post action=/guest#guest><label for=code>আপনার গেস্ট কোডটি লিখুন</label>"
        "<input id=code name=code placeholder=•••••• required maxlength=8 autocomplete=off autocapitalize=characters spellcheck=false%s>",
        view==GUEST_FIELD ? "" : " aria-invalid=true aria-describedby=why");
    if (view!=GUEST_FIELD) fprintf(f,"<b id=why role=alert>%s</b>",wrong[view]);
    fputs("<button type=submit>কোড দিয়ে চালু করুন</button></form>",f);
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
          BAD "article>div,section{color:#3d5165;text-align:center}section{margin-top:18px}"
          "code,strong{display:block;font-size:22px;line-height:1.5;font-weight:700;color:#0b2239;white-space:nowrap}"
          "code{font-family:ui-monospace,Menlo,monospace;font-size:21px;letter-spacing:-.02em}"
          "div b{display:inline-block;margin-top:4px;padding:2px 12px;border-radius:99px;background:#dff1f3;color:#0a667e;"
          "font-size:14px;font-weight:650}.private b{background:#ffe7c7;color:#7a4100}",guest==GUEST_NONE ? "" :
          "form{margin-top:12px;padding:20px;border-radius:22px;background:#fff}"
          "label{display:block;font-weight:650}"
          "input{display:block;width:100%;height:56px;margin-top:8px;padding:0 10px;border:2px solid #8ba0b1;border-radius:13px;"
          "background:#fff;color:#0b2239;font:700 22px ui-monospace,Menlo,monospace;letter-spacing:.28em;text-align:center;"
          "text-transform:uppercase}[aria-invalid]{border-color:#b82436}"
          "form b{display:block;margin-top:12px;padding:10px 14px;border-radius:12px;background:#fde4e7;color:#b82436;font-size:15px;"
          "line-height:1.5}button{margin-top:14px}");
    open_page(f,p->brand,p->brand,"",style,blocked ? SIGN(STOP) : SIGN(WAVES "<path d='M3 3l18 18'/>"),blocked ? "বন্ধ" : "অনিবন্ধিত");
    fputs("</header><article>",f);
    fputs("<h1>",f);
    text(f,blocked ? "সংযোগ বন্ধ আছে" : p->start_title);
    fputs("</h1><p>",f);
    text(f,blocked ? "সংযোগ চালু করতে অ্যাডমিনের সঙ্গে যোগাযোগ করুন।" : p->start_message);
    fputs("</p>",f);
    if (blocked) customer(f,blocked,p);
    if (mac) {
        /* The same bit as in policy/nearby.c: an address the phone made up for this network. */
        bool made=mac[0]&2;
        fprintf(f,CUT "<div%s>আপনার ডিভাইসের MAC<code>%02X:%02X:%02X:%02X:%02X:%02X</code><b>%s MAC</b></div>",
            made ? " class=private" : "",mac[0],mac[1],mac[2],mac[3],mac[4],mac[5],made ? "Private" : "Device");
    }
    if (*phone) {
        if (!mac) fputs(CUT,f);
        fputs("<section>যোগাযোগের নম্বর<strong>",f);
        text(f,p->support);
        fprintf(f,"</strong></section></article><a class=info href=\"tel:%s\">" PHONE "কল করুন</a>",phone);
    } else fputs("</article>",f);
    fputs("<a href=/>আবার দেখুন</a>",f);
    guest_code(f,guest);
    close_page(f);
    return fflush(f) || ferror(f) ? DB_ERROR : OK;
}

/* Nothing to pay and nothing to read twice: the words of the portal itself. */
int portal_render_note(FILE *f,const char *title,const char *words)
{
    if (!f || !title || !words) return BAD_INPUT;
    open_page(f,title,NULL,"","main{padding-top:24px}h1{font-size:22px}",NULL,NULL);
    fputs("<article><h1>",f);
    text(f,title);
    fputs("</h1><p>",f);
    text(f,words);
    fputs("</p></article><a href=/>আবার খুলুন</a>",f);
    close_page(f);
    return fflush(f) || ferror(f) ? DB_ERROR : OK;
}
