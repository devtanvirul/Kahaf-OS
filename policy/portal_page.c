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
#define WALLET "<svg viewBox='0 0 24 24' aria-hidden=true><path d='M20 8V5H5a3 3 0 0 0-3 3v10a2 2 0 0 0 2 2h16V9H5M22 12h-7v5h7z'/></svg>"
/* The colours of a state: the round sign, the word in the corner and the bill. */
#define GOOD ".state,em{background:#dcfaf1;color:#006454}"
#define WARN ".state,em{background:#fff1d6;color:#824709}"
#define BAD ".state,em{background:#ffe9ef;color:#b12149}"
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

/* One look for every page, the Ridge design in flat colours. Phones show some of
 * these pages in a little window over the connection check, so nothing is loaded:
 * the landscape is part of the page. chip is the word in the corner, or NULL. */
static void open_page(FILE *f,const char *title,const char *brand,const char *head,const char *style,const char *chip)
{
    /* The name of this system says nothing to a customer. An own name is shown. */
    bool own=brand && strcmp(brand,"Kahaf OS");
    if (brand && !own && title==brand) title="ইন্টারনেট";
    fprintf(f,"<!doctype html><html lang=bn><meta charset=utf-8>"
          "<meta name=viewport content='width=device-width, initial-scale=1'>%s<title>",head);
    text(f,title);
    fputs("</title><style>*{box-sizing:border-box}"
          "body{margin:0;padding:max(12px,3vh) 12px 20px;background:#f4f7fc;color:#122442;"
          "font:14px/1.65 Inter,system-ui,'Noto Sans Bengali',sans-serif;-webkit-text-size-adjust:100%}"
          "main{max-width:362px;margin:0 auto;padding:0 15px 18px;overflow:hidden;background:#fff;border:1px solid #dce4f0;"
          "border-radius:24px;box-shadow:0 12px 34px #153c7914;overflow-wrap:anywhere;text-align:center}"
          "header{position:relative;display:flex;align-items:flex-start;gap:9px;min-height:146px;margin:0 -15px;padding:11px 13px 108px;"
          "background:#152d54;color:#fff;font-size:16px;font-weight:700;line-height:1.35;text-align:left}"
          "header>*{position:relative}"
          "header>.sky{position:absolute;inset:auto 0 0;width:100%;height:106px;stroke:none}header>span{flex:1;min-width:0;padding-top:3px}"
          "em{flex:none;margin-top:2px;padding:3px 10px;border-radius:20px;font-size:12px;font-style:normal;font-weight:600;line-height:1.6}"
          "em:before{content:'';display:inline-block;width:6px;height:6px;margin-right:6px;border-radius:50%;background:currentColor;"
          "vertical-align:middle}"
          "svg{fill:none;stroke:currentColor;stroke-width:2;stroke-linecap:round;stroke-linejoin:round}"
          ".state{position:relative;display:block;width:54px;height:54px;margin:-27px auto 8px;padding:11px;border:4px solid #fff;"
          "border-radius:50%;box-shadow:0 5px 14px #153c791a;stroke-width:1.65}"
          "h1{margin:0 0 6px;font-size:21px;font-weight:700;line-height:1.45;text-wrap:balance}"
          "main>p{margin:0;color:#41536f;white-space:pre-wrap;text-wrap:pretty}"
          "main>a,button,summary{display:flex;align-items:center;justify-content:center;gap:8px;width:100%;min-height:47px;"
          "margin-top:10px;padding:8px 14px;border:1px solid #c8d5e8;border-radius:13px;background:#fff;color:#122442;font:inherit;"
          "font-weight:600;line-height:1.4;text-align:center;text-decoration:none;cursor:pointer}"
          "main>a:active,button:active,summary:active{filter:brightness(.95)}"
          ":focus-visible{outline:2px solid #205adc;outline-offset:2px}"
          "main>a>svg,summary>svg{flex:none;width:17px;height:17px}"
          "dl{display:grid;grid-template-columns:auto minmax(0,1fr);margin:10px 0 0;padding:7px 15px;border-radius:13px;"
          "background:#edf3fc;font-size:14px;text-align:left}dt,dd{margin:0;padding:6px 0;color:#41536f}"
          "dd{padding-left:12px;text-align:right;font-size:14px;font-weight:650}"
          "dt:first-child:not(:nth-last-child(2)),dt:first-child+dd:not(:last-child){padding-bottom:10px;border-bottom:1px dashed #c8d5e8}"
          "footer{max-width:330px;margin:0 auto;padding-top:14px;border-top:1px solid #dce4f0;text-align:center;font-size:12px;"
          "line-height:1.6;color:#53657e}main footer{margin-top:16px}footer b{color:#41536f}"
          "footer a{color:#1849ad;font-weight:600;text-decoration:none}",f);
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
    if (chip) fprintf(f,"<em>%s</em>",chip);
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
    fprintf(f,"<div class=pay><div class=amt><span>%s</span><strong>৳%" PRId64 "</strong></div>",
            bill_name(n),n->bill);
    modules(f,q);
    if (*q->name) { fputs("<div class=to>প্রাপক: <b>",f); text(f,q->name); fputs("</b></div>",f); }
    fprintf(f,"</div><ol><li><b>এই পাতার স্ক্রিনশট নিন</b><br>অন্য ফোন থাকলে সরাসরি স্ক্যান করুন।</li>"
            "<li><b>বিকাশ, নগদ বা যেকোনো ব্যাংকের অ্যাপে QR স্ক্যান খুলুন</b><br>গ্যালারি থেকে স্ক্রিনশটটি বেছে নিন।</li>"
            "<li><b>৳%" PRId64 " লিখে টাকা পাঠান</b><br>আগে প্রাপকের নাম মিলিয়ে নিন।</li></ol>",n->bill);
    if (link) fputs("<a class=info href=/paid>" TICK "টাকা পাঠিয়েছি</a>",f);
}

#define PAY_STYLE ".pay{margin-top:14px;padding:10px 12px 12px;border:2px solid #2258ce;border-radius:18px}" \
    ".amt{display:flex;align-items:center;justify-content:space-between;color:#1849ad;font-weight:600}.amt strong{font-size:28px;color:#122442}" \
    ".qr{display:block;width:100%%;max-width:%dpx;margin:4px auto 6px;background:#fff;stroke:#000;stroke-width:1;stroke-linecap:butt;shape-rendering:crispEdges}" \
    ".to{font-size:13px;color:#41536f}.to b{color:#122442}" \
    "ol{margin:12px 0 0;padding:4px 14px;border-radius:13px;background:#edf3fc;font-size:12.5px;line-height:1.5;text-align:left;color:#41536f;" \
    "list-style:none;counter-reset:n}li{position:relative;padding:9px 0 9px 36px;counter-increment:n}li+li{border-top:1px dashed #c8d5e8}" \
    "li:before{content:counter(n,bengali);position:absolute;left:0;top:11px;width:25px;height:25px;border-radius:50%%;background:#152d54;color:#69e7d1;" \
    "font-weight:700;line-height:25px;text-align:center}li b{font-size:13.5px;color:#122442}" \
    "summary{border-color:#c8d5e8!important;background:#fff!important;color:#122442!important}" \
    ".open{margin-top:10px;padding:10px;border-radius:13px;background:#e8efff;font-size:12.5px;font-weight:600;color:#1849ad}" \
    ".open i{display:inline-block;margin:5px 3px 0;padding:1px 11px;border:1px solid #adc5ff;border-radius:99px;background:#fff;font-style:normal}"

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
    char head[256],timer[640]="";
    snprintf(head,sizeof head,"<meta http-equiv=Content-Security-Policy content=\"default-src 'none'; "
             "style-src 'unsafe-inline'; form-action %s; base-uri 'none'\"><meta name=referrer content=%s>",
             token ? "'self'" : "'none'",token ? "same-origin" : "no-referrer");
    /* The line under the header runs out with the seconds. */
    if (view==PAGE_TIMED) snprintf(timer,sizeof timer,
        "div{flex:none;margin-top:1px;padding:3px 9px;border-radius:20px;background:#fff1d6;font-size:11.5px;font-weight:500;color:#824709}"
        "u{display:inline-block;height:1.35em;overflow:hidden;"
        "vertical-align:bottom;text-decoration:none;font-weight:700}"
        "i{display:block;font-style:normal;text-align:right;animation:n %ds steps(%d) forwards}"
        "s{position:absolute;left:0;right:0;bottom:-3px;height:3px;background:#69e7d1;transform-origin:left;"
        "animation:s %ds linear forwards}@keyframes n{to{transform:translateY(-%.4f%%)}}"
        "@keyframes s{to{transform:scaleX(0)}}",p->seconds-1,p->seconds-1,p->seconds,
        100.0*(p->seconds-1)/p->seconds);
    bool pays=portal_pays(p,n->access) && view!=PAGE_TIMED && view!=PAGE_BRIEF;
    char style[4096],code[2048]="",corner[48];
    /* A code with many modules needs more room for the camera. */
    if (pays) snprintf(code,sizeof code,PAY_STYLE,p->qr->side>45 ? 290 : 236);
    snprintf(style,sizeof style,"%s"
          "section{display:flex;align-items:center;justify-content:space-between;gap:12px;margin-top:14px;padding:10px 15px;"
          "border-radius:13px;background:#163669;color:#fff}section strong{color:#71f7da}"
          "strong{font-size:26px;line-height:1.4;font-weight:700;font-variant-numeric:tabular-nums}"
          "summary,.info{border-color:#184abe!important;background:#2258ce!important;color:#fff!important}"
          "summary{list-style:none}summary::-webkit-details-marker{display:none}"
          "details[open]{margin-top:10px;border:1px solid #dce4f0;border-radius:13px;text-align:left}"
          "[open] summary{justify-content:flex-start;min-height:0;margin:0;padding:11px 14px 0;border:0;"
          "background:none!important;color:inherit!important}"
          "details p{margin:0;padding:4px 14px 12px;color:#41536f;white-space:pre-wrap}form{margin:0}%s%s",
          grace ? WARN : BAD,timer,code);
    open_page(f,p->brand,p->brand,head,style,view==PAGE_TIMED ? NULL : chip(n,corner));
    if (view==PAGE_TIMED) countdown(f,p->seconds);
    fprintf(f,"</header>%s<h1>",grace ? SIGN(CLOCK) : SIGN(LOCK));
    if (n->months) later(f,n,date);
    else {
        fill(f,title,n,date);
        fputs("</h1><p>",f);
        fill(f,message,n,date);
    }
    if (pays) {
        fputs("</p>",f);
        pay(f,n,p,view==PAGE_OPEN && !n->spent);
        fputs("<details><summary>বিলের হিসাব দেখুন</summary><dl><dt>গ্রাহক</dt><dd>",f);
    } else fprintf(f,"</p><section>%s<strong>৳%" PRId64 "</strong></section><dl><dt>গ্রাহক</dt><dd>",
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
    fputs("<dl><dt>গ্রাহক</dt><dd>",f);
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
    open_page(f,p->brand,p->brand,"",BAD "section{display:flex;align-items:center;justify-content:space-between;margin-top:14px;padding:10px 15px;"
          "border-radius:13px;background:#163669;color:#fff}section strong{color:#71f7da}strong{font-size:26px;line-height:1.4}"
          "form{margin-top:10px;padding:14px 15px 15px;border-radius:13px;background:#edf3fc}label{display:block;font-size:13px;color:#41536f}"
          "input{display:block;width:100%;height:54px;margin:6px 0 13px;padding:0 10px;border:1.5px solid #7589a7;border-radius:13px;"
          "background:#fff;color:#122442;font:600 18px Inter,system-ui,'Noto Sans Bengali',sans-serif;text-align:center}"
          "#last{font-family:ui-monospace,Menlo,monospace;letter-spacing:.3em}"
          "form b{display:block;margin-bottom:12px;padding:8px 10px;border-radius:10px;background:#ffe9ef;color:#b12149;font-size:13px;line-height:1.5}"
          "button{margin:0;border-color:#184abe;background:#2258ce;color:#fff}",chip(n,corner));
    fprintf(f,"</header>" SIGN(LOCK) "<h1>টাকা পাঠিয়েছেন?</h1><p>নিচের তিনটি ঘর পূরণ করে জমা দিন।</p>"
          "<section>মোট বিল<strong>৳%" PRId64 "</strong></section><form method=post action=/paid>",n->bill);
    if (why) fprintf(f,"<b role=alert>%s</b>",why);
    fputs("<label for=name>আপনার নাম</label><input id=name name=name required maxlength=40 autocomplete=name",f);
    value(f,typed->name);
    fputs("><label for=amount>কত টাকা পাঠিয়েছেন</label><input id=amount name=amount required maxlength=10 inputmode=numeric autocomplete=off",f);
    value(f,typed->amount);
    fputs("><label for=last>যে নম্বর থেকে পাঠিয়েছেন, তার শেষ ৪টি সংখ্যা</label>"
          "<input id=last name=last required maxlength=16 inputmode=numeric autocomplete=off",f);
    value(f,typed->last);
    fputs("><button type=submit>জমা দিন</button></form><a href=/bill>QR আবার দেখুন</a>",f);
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
        *const signs[]={SIGN(CLOCK),SIGN(WAVES),SIGN(LOCK)};
    char style[512];
    snprintf(style,sizeof style,"%smain>.info{border-color:#184abe;background:#2258ce;color:#fff}",looks[view]);
    open_page(f,p->brand,p->brand,"",style,chips[view]);
    fprintf(f,"</header>%s",signs[view]);
    if (view==CLAIM_FOUND) {
        fputs("<h1>বিল পরিশোধ হয়েছে</h1><p>ধন্যবাদ। আপনার ইন্টারনেট সংযোগ চালু আছে।</p><dl>",f);
        if (n->paid) fprintf(f,"<dt>জমা হয়েছে</dt><dd>৳%" PRId64 "</dd>",n->paid);
        fputs("<dt>বাকি</dt><dd>নেই",f);
        if (n->fee) fprintf(f,"</dd><dt>মেয়াদ</dt><dd>%02d/%02d/%04d",n->end%100,n->end/100%100,n->end/10000);
        fputs("</dd></dl>",f);
    } else {
        bool grace=n->access==ALLOW_GRACE,wait=view==CLAIM_LOOKING;
        fputs(!wait ? "<h1>টাকা পাওয়া যায়নি</h1><p>আপনার নামে এই টাকা এখনও মেলেনি। টাকা পাঠিয়ে থাকলে যোগাযোগ করুন।</p>" :
              grace ? "<h1>ধন্যবাদ, আমরা জেনেছি</h1><p>টাকা মিলিয়ে দেখা হচ্ছে। আপনার ইন্টারনেট চালুই আছে।</p>" :
              "<h1>ধন্যবাদ, আমরা জেনেছি</h1><p>টাকা মিলিয়ে দেখা হচ্ছে। টাকা মিললে ইন্টারনেট চালু হবে, পাতাটি নিজেই বদলাবে।</p>",f);
        fputs("<dl><dt>নাম</dt><dd>",f);
        text(f,c->name);
        fprintf(f,"</dd><dt>পাঠিয়েছেন</dt><dd>৳%" PRId64 "</dd><dt>নম্বরের শেষ ৪ সংখ্যা</dt><dd>%s</dd><dt>জানানোর সময়</dt><dd>",c->amount,c->last);
        moment(f,c->at);
        fprintf(f,"</dd><dt>মোট বিল</dt><dd>৳%" PRId64 "</dd></dl>",n->bill);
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
    open_page(f,p->brand,p->brand,"",GOOD "h1{font-size:18px}main>a{margin-top:14px}","চালু");
    fprintf(f,"</header>" SIGN(WAVES)
          "<h1>ইন্টারনেট চালু আছে, এই পাতাটি বন্ধ করতে পারেন।</h1>%s",
          bill ? "<a href=/bill>বিলের তথ্য দেখুন</a>" : "");
    close_page(f);
    return fflush(f) || ferror(f) ? DB_ERROR : OK;
}

/* The internet works and nothing is due. */
int portal_render_on(FILE *f,const Notice *n,const PortalPrefs *p,bool welcome)
{
    if (!f || !n || !p || n->access!=ALLOW || !portal_valid(p) || !panel_text(n->name,sizeof n->name,128) ||
        (p->show_phone && !panel_text(n->phone,sizeof n->phone,32))) return BAD_INPUT;
    open_page(f,p->brand,p->brand,"",GOOD,n->fee ? "সক্রিয়" : "ফ্রি");
    fputs("</header>" SIGN(WAVES),f);
    fputs(welcome ? "<h1>স্বাগতম! ইন্টারনেট চালু হয়েছে</h1><p>আপনার ডিভাইসটি যুক্ত হয়েছে। এই পাতাটি বন্ধ করতে পারেন।</p>" :
          "<h1>ইন্টারনেট চালু আছে</h1><p>অনুমোদিত ডিভাইসে কোনো পোর্টাল দেখানো হবে না।</p>",f);
    customer(f,n,p);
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
    fputs("<hr><a class=guest id=guest href=/guest#guest>" GIFT "আপনি কি গেস্ট?</a>",f);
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
    char style[2560];
    snprintf(style,sizeof style,"%s%s",
          BAD "div,section{margin-top:10px;padding:11px 15px;border-radius:13px;"
          "background:#edf3fc;font-size:12.5px;color:#41536f}"
          "code,strong{display:block;font-size:17px;line-height:1.6;font-weight:700;color:#122442;white-space:nowrap}"
          "code{font-family:ui-monospace,Menlo,monospace;font-size:16px}"
          "div b{display:inline-block;margin-top:4px;padding:1px 10px;border-radius:99px;background:#e8efff;color:#1849ad;"
          "font-size:11.5px;font-weight:600}.private b{background:#fff1d6;color:#824709}"
          "section+a{border-color:#184abe;background:#2258ce;color:#fff}",guest==GUEST_NONE ? "" :
          "hr{margin:16px 0 0;border:0;border-top:1px dashed #c8d5e8}main>.guest{margin-top:14px;border-color:#adc5ff;background:#e8efff;color:#1849ad}"
          "form{margin-top:10px;padding:14px 15px 15px;border-radius:13px;background:#edf3fc}"
          "label{display:block;font-size:13px;color:#41536f}"
          "input{display:block;width:100%;height:54px;margin-top:8px;padding:0 10px;border:1.5px solid #7589a7;border-radius:13px;"
          "background:#fff;color:#122442;font:700 22px ui-monospace,Menlo,monospace;letter-spacing:.28em;text-align:center;"
          "text-transform:uppercase}[aria-invalid]{border-color:#b12149}"
          "form b{display:block;margin-top:8px;padding:8px 10px;border-radius:10px;background:#ffe9ef;color:#b12149;font-size:13px;"
          "line-height:1.5}button{border-color:#184abe;background:#2258ce;color:#fff}");
    open_page(f,p->brand,p->brand,"",style,blocked ? "বন্ধ" : "অনিবন্ধিত");
    fputs("</header>",f);
    fputs(blocked ? SIGN(LOCK) : SIGN(WAVES "<path stroke=#ffe9ef stroke-width=6 d='M4 4l16 16'/><path d='M3 3l18 18'/>"),f);
    fputs("<h1>",f);
    text(f,blocked ? "সংযোগ বন্ধ আছে" : p->start_title);
    fputs("</h1><p>",f);
    text(f,blocked ? "সংযোগ চালু করতে অ্যাডমিনের সঙ্গে যোগাযোগ করুন।" : p->start_message);
    fputs("</p>",f);
    if (blocked) customer(f,blocked,p);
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
    guest_code(f,guest);
    close_page(f);
    return fflush(f) || ferror(f) ? DB_ERROR : OK;
}

/* Nothing to pay and nothing to read twice: the words of the portal itself. */
int portal_render_note(FILE *f,const char *title,const char *words)
{
    if (!f || !title || !words) return BAD_INPUT;
    open_page(f,title,NULL,"","main{padding-top:24px}h1{font-size:18px}main>a{margin-top:16px}",NULL);
    fputs("<h1>",f);
    text(f,title);
    fputs("</h1><p>",f);
    text(f,words);
    fputs("</p><a href=/>আবার খুলুন</a>",f);
    close_page(f);
    return fflush(f) || ferror(f) ? DB_ERROR : OK;
}
