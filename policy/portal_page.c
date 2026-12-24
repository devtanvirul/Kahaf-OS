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
        message(p->start_title,90,false) && message(p->start_message,650,true);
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

static void fill(FILE *f,const char *s,const Notice *n,const char *date)
{
    while (*s) {
        if (!strncmp(s,"{name}",6)) { text(f,n->name); s+=6; }
        else if (!strncmp(s,"{bill}",6)) { fprintf(f,"৳%" PRId64,n->fee); s+=6; }
        else if (!strncmp(s,"{date}",6)) { text(f,date); s+=6; }
        else escape(f,*s++);
    }
}

int portal_render(FILE *f,const Notice *n,const PortalPrefs *p)
{
    return portal_render_ack(f,n,p,NULL);
}

/* A same-origin referrer lets browsers send a usable Origin with the form.
 * With no-referrer they send "Origin: null" instead. */
int portal_render_ack(FILE *f,const Notice *n,const PortalPrefs *p,const char *token)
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
    if (n->due) snprintf(date,sizeof date,"%02d/%02d/%04d",n->due%100,n->due/100%100,n->due/10000);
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
    if (token) fputs("button{width:100%;margin-top:12px;padding:12px;border:0;border-radius:12px;"
                     "font:inherit;color:white;background:#172032;cursor:pointer}",f);
    fputs("</style><main><header>",f);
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
    fputs("<details><summary>বিল পরিশোধের তথ্য</summary><p>",f);
    fill(f,*p->contact ? p->contact : "বিল পরিশোধের জন্য নেটওয়ার্ক অ্যাডমিনের সঙ্গে যোগাযোগ করুন।",n,date);
    fputs("</p></details>",f);
    if (*phone) {
        fprintf(f,"<a href=\"tel:%s\">যোগাযোগ করুন · ",phone);
        text(f,p->support);
        fputs("</a>",f);
    }
    if (token) fprintf(f,"<form method=post action=/ack><input type=hidden name=token value=%s>"
                         "<button type=submit>বুঝেছি</button></form>",token);
    fputs("</main></html>",f);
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
