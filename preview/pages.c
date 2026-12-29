/* The customer pages of this version with made-up data, one file for each state.
 * For pictures and the standalone demo. Never on the router. */
#include "../policy/portal_settings.h"
#include <assert.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static int in_days(int n)
{
    time_t at=time(NULL)+21600+n*86400;
    struct tm *d=gmtime(&at);
    return (d->tm_year+1900)*10000+(d->tm_mon+1)*100+d->tm_mday;
}

/* A pattern that looks like a code and pays nobody. */
static void sample(PayQr *q)
{
    *q=(PayQr){.shown=QR_ON|QR_GRACE|QR_EXPIRED,.open=OPEN_ON|OPEN_BKASH|OPEN_NAGAD|OPEN_WHATSAPP,.pace=128,.side=33,.name="SAMPLE, DO NOT PAY"};
    for (int y=0;y<33;y++) for (int x=0;x<33;x++) {
        int cx=x<8 ? 3 : x>24 ? 29 : -9,cy=y<8 ? 3 : y>24 ? 29 : -9,far=0;
        bool eye=cx>0 && cy>0 && !(cx>9 && cy>9),dark;
        if (eye) { int dx=x>cx ? x-cx : cx-x,dy=y>cy ? y-cy : cy-y; far=dx>dy ? dx : dy; }
        dark=eye ? far==3 || far<2 : (x*7+y*13+x*y*5)%11<5;
        int at=y*33+x;
        if (dark) q->bits[at/8]|=(uint8_t)(0x80>>at%8);
    }
}

int main(int count,char **words)
{
    assert(count==2 && !chdir(words[1]));
    static PayQr q;
    sample(&q);
    PortalPrefs p={"নীলাকাশ নেটওয়ার্ক","01700000000","","বিল পরিশোধের সময় হয়েছে","প্রিয় {name}, সংযোগ চালু রাখতে আগামী {left} দিনের মধ্যে {bill} পরিশোধ করুন।",
        "ইন্টারনেটের মেয়াদ শেষ","ইন্টারনেট চালু করতে অনুগ্রহ করে বকেয়া বিল পরিশোধ করুন।",true,"আপনার ইন্টারনেট এখনও সচল হয়নি",
        "ইন্টারনেট চালু করতে এই MAC ঠিকানাটি অ্যাডমিনকে দিন।",10,NULL};
    Notice grace={.access=ALLOW_GRACE,.end=in_days(-4),.due=in_days(3),.days=4,.left=3,.fee=500,.extra=67,.extra_days=4,.bill=567,.name="রহিম উদ্দিন",.phone="01711000000"},
        ended=grace,on=grace,blocked=grace;
    ended.access=NOTICE_ONLY; ended.due=in_days(-8); ended.days=8; ended.left=0; ended.extra=117; ended.extra_days=7; ended.bill=617;
    on.access=ALLOW; on.end=in_days(26); on.left=26; on.paid=617;
    blocked.access=DENY;
    Claim c={.owner=1,.day=in_days(0),.state=CLAIM_WAITS,.revision=3,.at=time(NULL),.amount=617,.last="4821",.name="রহিম উদ্দিন"};
    const uint8_t mac[6]={2,0xca,0x11,0,0,0x31};
    PortalPrefs pays=p;
    pays.qr=&q;
#define PAGE(name,call) do { FILE *f=fopen(name ".html","w"); assert(f && !call && !fclose(f)); } while (0)
    PAGE("grace",portal_render_page(f,&grace,&p,PAGE_OPEN,NULL));
    PAGE("soon",portal_render_page(f,&grace,&p,PAGE_TIMED,NULL));
    PAGE("expired",portal_render_page(f,&ended,&pays,PAGE_OPEN,NULL));
    PAGE("form",portal_render_tell(f,&ended,&pays,NULL,NULL));
    PAGE("wait",portal_render_claim(f,&ended,&pays,&c,CLAIM_LOOKING));
    PAGE("missed",portal_render_claim(f,&ended,&pays,&c,CLAIM_MISSED));
    PAGE("paid",portal_render_claim(f,&on,&pays,&c,CLAIM_FOUND));
    PAGE("on",portal_render_on(f,&on,&p,false));
    PAGE("blocked",portal_render_off(f,&p,&blocked,mac,GUEST_NONE));
    PAGE("new",portal_render_off(f,&p,NULL,mac,GUEST_LINK));
    PAGE("guest",portal_render_off(f,&p,NULL,mac,GUEST_WRONG));
    PAGE("done",portal_render_done(f,&p,true));
    PAGE("note",portal_render_note(f,"অনেক অনুরোধ আসছে","একটু পরে আবার চেষ্টা করুন।"));
    return 0;
}
