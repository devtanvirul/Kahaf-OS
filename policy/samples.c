#include "samples.h"
#include <string.h>

void sample_qr(PayQr *q)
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

#define VALUES "{name}\xef\xa3\xbe{bill}\xef\xa3\xbe{date}\xef\xa3\xbe{due}\xef\xa3\xbe{days}\xef\xa3\xbe{left}" WORD_ENDS
void sample_marks(PortalPrefs *p,Words *w)
{
    memset(w,0,sizeof *w);
    w->marks=true;
    w->own[W_WHATSAPP_ON]=p->qr && p->qr->open&OPEN_ON && p->qr->open&OPEN_WHATSAPP;
    char *to=w->store;
    for (int i=0;i<W_COUNT;i++,to+=4) {
        w->text[i]=to;
        if (i) { to[0]=(char)0xee; to[1]=(char)(0x80|i>>6); to[2]=(char)(0x80|(i&63)); }
    }
    p->words=w;
    p->support=SAMPLE_PHONE;
    p->show_phone=true;
    p->brand="\xee\x84\x80" WORD_ENDS;
    p->contact="\xee\x84\x82" VALUES;
    p->grace_title="\xee\x84\x83" VALUES;
    p->grace_message="\xee\x84\x84" VALUES;
    p->expired_title="\xee\x84\x85" VALUES;
    p->expired_message="\xee\x84\x86" VALUES;
    p->start_title="\xee\x84\x88" WORD_ENDS;
    p->start_message="\xee\x84\x89" WORD_ENDS;
}

int portal_sample(FILE *f,enum Sample sample,const PortalPrefs *prefs,int today,int64_t at,bool as_is)
{
    static const uint8_t private_mac[6]={2,0xca,0x11,0,0,0x31},own_mac[6]={0x40,0xca,0x11,0,0,0x31};
    PortalPrefs p=*prefs,plain=p;
    /* The payment part needs a QR, whether the owner has one or not. */
    PayQr qr;
    if (!as_is) {
        if (p.qr && p.qr->side) qr=*p.qr;
        else sample_qr(&qr);
        qr.shown=QR_ON|QR_GRACE|QR_EXPIRED;
        if (!(qr.open&OPEN_ON)) qr.open=OPEN_ON|OPEN_BKASH|OPEN_NAGAD|OPEN_WHATSAPP;
        p.qr=&qr;
        plain.qr=NULL;
    }
    Notice n={.access=ALLOW_GRACE,.end=billing_shift(today,-4),.due=billing_shift(today,3),.days=4,.left=3,.fee=500,.extra=67,.extra_days=4,
        .bill=567,.name="রহিম উদ্দিন",.phone="01711000000"};
    if (sample==S_ENDED || (sample>=S_FORM && sample<=S_WAIT) || sample==S_MISSED) {
        n.access=NOTICE_ONLY; n.due=billing_shift(today,-8); n.days=8; n.left=0; n.extra=117; n.extra_days=7; n.bill=617;
    }
    if (sample==S_PAID || sample==S_ON || sample==S_LAST || sample==S_WELCOME) {
        n.access=ALLOW; n.left=sample==S_LAST ? 0 : sample==S_PAID ? 30 : 16; n.end=billing_shift(today,n.left); n.paid=617;
        if (sample==S_WELCOME) n.fee=0;
    }
    if (sample==S_BLOCKED) n.access=DENY;
    if (sample>=S_MONTHS && sample<=S_MONTHS_ENDED) {
        n.months=sample==S_MONTHS_MANY ? 14 : 2;
        n.left=sample==S_MONTHS_FAR ? 9 : sample==S_MONTHS_LAST || sample==S_MONTHS_ENDED ? 0 : 3;
        n.days=30*n.months-n.left;
        n.due=billing_shift(today,sample==S_MONTHS_ENDED ? -1 : n.left);
        n.end=billing_shift(today,-n.days);
        n.plan.end=n.end;
        n.extra=n.extra_days=0;
        n.bill=n.fee*n.months;
        if (sample==S_MONTHS_ENDED) n.access=NOTICE_ONLY;
    }
    Claim c={.owner=1,.day=today,.state=CLAIM_WAITS,.revision=3,.at=at,.amount=617,.last="4821",.name="রহিম উদ্দিন"};
    switch (sample) {
    case S_SOON: return portal_render_page(f,&n,&p,PAGE_TIMED,NULL);
    case S_GRACE: case S_MONTHS: case S_MONTHS_FAR: case S_MONTHS_LAST: case S_MONTHS_MANY: case S_MONTHS_ENDED:
        return portal_render_page(f,&n,&plain,PAGE_OPEN,NULL);
    case S_ENDED: return portal_render_page(f,&n,&p,PAGE_OPEN,NULL);
    case S_FORM: return portal_render_tell(f,&n,&p,NULL,W_NONE);
    case S_FORM_NAME: return portal_render_tell(f,&n,&p,NULL,W_NO_NAME);
    case S_FORM_AMOUNT: return portal_render_tell(f,&n,&p,NULL,W_NO_AMOUNT);
    case S_FORM_LAST: return portal_render_tell(f,&n,&p,NULL,W_NO_LAST);
    case S_WAIT: case S_WAIT_ON: return portal_render_claim(f,&n,&p,&c,CLAIM_LOOKING);
    case S_MISSED: return portal_render_claim(f,&n,&p,&c,CLAIM_MISSED);
    case S_PAID: return portal_render_claim(f,&n,&p,&c,CLAIM_FOUND);
    case S_ON: case S_LAST: return portal_render_on(f,&n,&p,false);
    case S_WELCOME: return portal_render_on(f,&n,&p,true);
    case S_DONE: return portal_render_done(f,&p,true);
    case S_NEW: return portal_render_off(f,&p,NULL,private_mac,GUEST_LINK);
    case S_GUEST: return portal_render_off(f,&p,NULL,private_mac,GUEST_WRONG);
    case S_GUEST_FULL: return portal_render_off(f,&p,NULL,private_mac,GUEST_FULL);
    case S_GUEST_WAIT: return portal_render_off(f,&p,NULL,private_mac,GUEST_WAIT);
    case S_BLOCKED: return portal_render_off(f,&p,&n,own_mac,GUEST_NONE);
    case S_NOTE: return portal_render_note(f,&p,W_NO_NOTICE,W_NO_NOTICE_TEXT);
    case S_NOTE_REFUSED: return portal_render_note(f,&p,W_REFUSED,W_REFUSED_TEXT);
    case S_NOTE_STRANGE: return portal_render_note(f,&p,W_STRANGE,W_STRANGE_TEXT);
    case S_NOTE_NOWHERE: return portal_render_note(f,&p,W_NOWHERE,W_NOWHERE_TEXT);
    case S_NOTE_OLD: return portal_render_note(f,&p,W_OLD,W_OLD_TEXT);
    case S_NOTE_BUSY: return portal_render_note(f,&p,W_BUSY,W_BUSY_TEXT);
    case S_COUNT: break;
    }
    return BAD_INPUT;
}
