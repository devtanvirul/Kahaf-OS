#define _POSIX_C_SOURCE 200809L
#include "../../policy/portal_settings.h"
#include <assert.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>

static const char standard[]="প্রিয় {name}, আপনার বিল পরিশোধের তারিখ ছিল {due}। {days} দিন পার হয়ে গেছে। "
    "সংযোগ চালু রাখতে আগামী {left} দিনের মধ্যে {bill} পরিশোধ করুন।";
static PortalPrefs prefs={"Kahaf OS","+৮৮০ ১৭০০ ০০০০০০","{name} · {bill} · {date}",
    "বিল পরিশোধের সময় হয়েছে","আপনার মাসিক বিল বাকি আছে। সংযোগ চালু রাখতে নিচের তারিখের মধ্যে বিল পরিশোধ করুন।",
    "ইন্টারনেটের মেয়াদ শেষ","আপনার ইন্টারনেট ব্যবহারের মেয়াদ শেষ হয়েছে। সংযোগ আবার চালু করতে অনুগ্রহ করে বিল পরিশোধ করুন।",false,
    "আপনার ইন্টারনেট এখনও সচল হয়নি","আপনার ইন্টারনেট সক্রিয় করতে যোগাযোগ করুন।",10,NULL,NULL};

static void settings_checks(sqlite3 *db)
{
    PortalSettings old,current;
    assert(!portal_settings_read(db,&old) && old.revision==1);
    PortalSettings draft=old;
    strcpy(draft.data,"Kahaf\037+৮৮০ ১৭০০ ০০০০০০\037প্রথম লাইন\nপরের লাইন\037"
        "গ্রেস\037{name}\n{bill} · {date}\037শেষ\037বিল দিন\0370");
    assert(!portal_settings_save(db,&draft));
    assert(portal_settings_save(db,&old)==STALE);
    assert(!portal_settings_read(db,&current) && current.revision==2 &&
           !strcmp(current.data,draft.data));
    const char *bad[]={"A\037javascript:alert(1)\037\037g\037m\037e\037x\0370",
        "A\0371234\037\037g\037m\037e\037x\0371",
        "A\037\037\037g\037m\037e\037\n \0370",
        "A\037\037\037g\037m\037e\037x\0372",
        "A\037\037\037g\037m\037e\037x\0370\037",
        "A\037\037\037g\037m\037e\037x\0370n\037t",
        "A\037\037\037g\037m\037e\037x\0370\037n",
        "A\037\037\037g\037m\037e\037x\0370\037\037t",
        "A\037\037\037g\037m\037e\037x\0370\037n\037 ",
        "A\037\037\037g\037m\037e\037x\0370\037n\nn\037t",
        "A\037\037\037g\037m\037e\037x\0370\037n\037t\037",
        "A\037\037\037g\037m\037e\037x\0370\037n\037t\0374",
        "A\037\037\037g\037m\037e\037x\0370\037n\037t\03761",
        "A\037\037\037g\037m\037e\037x\0370\037n\037t\03705",
        "A\037\037\037g\037m\037e\037x\0370\037n\037t\037100",
        "A\037\037\037g\037m\037e\037x\0370\037n\037t\0372x",
        "A\037\037\037g\037m\037e\037x\0370\037n\037t\03720\0371",
        "A\037\037\037g\037m\037e\037x\0370\03720",
        "A\037\037\037g\037m\037e\037x\r\0370",
        "A\037\037\037g\037m\037e\037\xff\0370"};
    for (size_t i=0;i<sizeof bad/sizeof *bad;i++) {
        strcpy(current.data,bad[i]);
        assert(portal_settings_save(db,&current)==BAD_INPUT);
    }
    /* A row of an earlier package has no texts for new devices, own ones follow the flag. */
    char scratch[PORTAL_MAX+1];
    PortalPrefs seen;
    assert(portal_decode(draft.data,scratch,&seen) && !strcmp(seen.start_title,prefs.start_title) &&
           !strcmp(seen.start_message,prefs.start_message));
    assert(portal_decode("A\037\037\037g\037m\037e\037x\0371\037নতুন\037এক\nদুই",scratch,&seen) && seen.show_phone &&
           !strcmp(seen.start_title,"নতুন") && !strcmp(seen.start_message,"এক\nদুই") && seen.seconds==10);
    assert(portal_decode("A\037\037\037g\037m\037e\037x\0370\037n\037t\0375",scratch,&seen) && seen.seconds==5);
    assert(portal_decode("A\037\037\037g\037m\037e\037x\0370\037n\037t\03760",scratch,&seen) && seen.seconds==60);
    /* The row that an earlier package made for everybody. Own words stay as they are. */
    assert(portal_decode(old.data,scratch,&seen) && !strcmp(seen.grace_message,standard) &&
           !strcmp(seen.grace_title,"বিল পরিশোধের সময় হয়েছে"));
    assert(portal_decode("A\037\037\037g\037{date} {days}\037e\037x\0370",scratch,&seen) &&
           !strcmp(seen.grace_message,"{date} {days}"));
    char message[1954]={0};
    for (int i=0;i<651;i++) memcpy(message+3*i,"ক",3);
    PortalPrefs view=prefs;
    view.expired_message=message;
    assert(!portal_valid(&view));
    message[1950]=0;
    assert(portal_valid(&view));
    assert(!sqlite3_exec(db,"CREATE TEMP TRIGGER refuse BEFORE UPDATE ON portal_settings "
        "BEGIN SELECT RAISE(ABORT,'cut'); END",NULL,NULL,NULL));
    old.revision=2;
    assert(portal_settings_save(db,&old)==DB_ERROR);
    assert(!sqlite3_exec(db,"DROP TRIGGER refuse",NULL,NULL,NULL));
    assert(!portal_settings_read(db,&current) && current.revision==2 &&
           !strcmp(current.data,draft.data));
    puts("PASS settings revision, Unicode limits, multiline, unsafe dial and rollback");
}

/* The words of a page for a notice, without its style. */
static void page(const Notice *n,const char *title,const char *message,const char *wanted)
{
    PortalPrefs p=prefs;
    p.support="";
    p.grace_title=p.expired_title=title;
    p.grace_message=p.expired_message=message;
    char *body=NULL,all[1024];
    size_t size;
    FILE *f=open_memstream(&body,&size);
    assert(f && !portal_render(f,n,&p) && !fclose(f));
    snprintf(all,sizeof all,"</header><article><h1>%s</p>",wanted);
    /* A bill with a last day shows how far it is, then the amount. */
    bool way=n->access==ALLOW_GRACE && n->left>=0 && n->days+n->left>0;
    if (!strstr(body,all) || !strstr(body,"<em><svg class=state") || !strstr(body,"<hr><section>") || way!=(strstr(body,!n->left ? "<div class=\"trip last\">" : n->left<=3 ? "<div class=\"trip soon\">" : "<div class=trip>")!=NULL)) { fprintf(stderr,"%s\nin %s\n",all,body); abort(); }
    free(body);
}

/* Days, with proper words for the first, the last and no last one. */
static void words(void)
{
    Notice n={.access=ALLOW_GRACE,.name="<রিমা>",.fee=500,.bill=500,.end=20240228,.due=20240311,.days=1,.left=11};
    page(&n,"{name} {left}",standard,"&lt;রিমা&gt; ১১</h1><p>প্রিয় &lt;রিমা&gt;, আপনার বিল পরিশোধের তারিখ ছিল 28/02/2024। "
        "১ দিন পার হয়ে গেছে। সংযোগ চালু রাখতে আগামী ১১ দিনের মধ্যে ৳500 পরিশোধ করুন।");
    n=(Notice){.access=ALLOW_GRACE,.name="রিমা",.fee=500,.bill=1250,.extra=950,.extra_days=57,.credit=200,.end=20261031,.due=20270105,
        .days=57,.left=9};
    char *body=NULL;
    size_t size;
    FILE *f=open_memstream(&body,&size);
    assert(f && !portal_render(f,&n,&prefs) && !fclose(f));
    assert(strstr(body,"রিমা · ৳1250 · 05/01/2027") &&
        strstr(body,"<section>মোট বিল<strong>৳1250</strong></section><details><summary>বিলের হিসাব দেখুন</summary><dl><dt>গ্রাহক</dt><dd>রিমা</dd><dt>মাসিক বিল</dt><dd>৳500</dd>"
        "<dt>বাড়তি ৫৭ দিনের বিল</dt><dd>৳950</dd><dt>জমা আছে</dt><dd>৳200</dd>"));
    free(body);
    n=(Notice){.access=ALLOW_GRACE,.name="<রিমা>",.fee=500,.bill=500,.end=20240228,.due=20240311,.days=1,.left=11};
    n.days=12; n.left=0;
    page(&n,"{days} {left}",standard,"১২ ০</h1><p>প্রিয় &lt;রিমা&gt;, আপনার বিল পরিশোধের তারিখ ছিল 28/02/2024। "
        "১২ দিন পার হয়ে গেছে। সংযোগ চালু রাখতে আজকের মধ্যে ৳500 পরিশোধ করুন।");
    n.days=1234; n.left=-1; n.due=0;
    page(&n,"{left} {date}",standard,"সীমাহীন সীমাহীন</h1><p>প্রিয় &lt;রিমা&gt;, আপনার বিল পরিশোধের তারিখ ছিল 28/02/2024। "
        "১২৩৪ দিন পার হয়ে গেছে। সংযোগ চালু রাখতে যত দ্রুত সম্ভব ৳500 পরিশোধ করুন।");
    /* The same words with the other spelling of one letter, and off on the day itself. */
    n=(Notice){.access=NOTICE_ONLY,.name="রিমা",.end=20240331,.due=20240311};
    page(&n,"{due} {date}","{days} দিন পার হয়ে গেছে। {days} দিন পার হ\xe0\xa6\xaf\xe0\xa6\xbcে গেছে। {days} {day}",
        "11/03/2024 11/03/2024</h1><p>আজই শেষ তারিখ। আজই শেষ তারিখ। ০ {day}");
    puts("PASS days since and until, first and last day, no last day, digits and both spellings");
}

/* The words of a customer who pays next month, and the page after the payment. */
static void later(sqlite3 *db)
{
    ChangeSet c={.customer=2,.request=1,.day=20261225,.change=ENROLL,.cap=1,.name="রহিম",.phone="",
        .plan={20261225,25,5,500,0,false,false}};
    assert(!registry_change(db,&c));
    c.change=ATTACH; c.device=9; c.mac="02AB00000009"; c.request=2; c.expected=1;
    assert(!registry_change(db,&c));
    Station s={2,9,"02AB00000009"};
    Entry e;
    assert(!store_latest(db,2,&e));
    Plan q;
    assert(!billing_postpone(&e.account,20261228,20270205,false,&q) && !store_plan(db,2,2,0,20261228,q));
    static const struct { int day; enum PortalView view; const char *want[5],*no; } at[]={
        {20270120,PAGE_OPEN,{"</svg>১ মাস বাকি</em>","<h1>আপনার ১ মাসের বিল বাকি</h1><p>05/02/2027 তারিখের মধ্যে বিল পরিশোধ করুন।</p>",
            "মোট বিল<strong>৳500</strong>","<dt>26/12 থেকে 25/01</dt><dd>৳500</dd><dt>বিল দেওয়ার শেষ তারিখ</dt><dd>05/02/2027</dd></dl>","বুঝেছি"},"26/01"},
        {20270202,PAGE_TIMED,{"সেকেন্ড পরে বন্ধ হবে","<h1>আপনার ২ মাসের বিল বাকি</h1><p>আগামী ৩ দিনের মধ্যে বিল দিলে সংযোগ চালু থাকবে।</p>",
            "মোট বিল<strong>৳1000</strong>","<dt>26/12 থেকে 25/01</dt><dd>৳500</dd><dt>26/01 থেকে 25/02</dt><dd>৳500</dd><dt>বিল দেওয়ার","/bill"},"জমা আছে"},
        {20270205,PAGE_OPEN,{"২ মাস বাকি","আজকের মধ্যে বিল দিলে সংযোগ চালু থাকবে।","৳1000","05/02/2027","বুঝেছি"},"বাড়তি"},
        {20270208,PAGE_BRIEF,{"</svg>মেয়াদ শেষ</em>","<h1>ইন্টারনেটের মেয়াদ শেষ</h1><p>২ মাসের বিল দিলে সংযোগ আবার চালু হবে।</p>",
            "মোট বিল<strong>৳1000</strong>","<dt>মেয়াদ ছিল</dt><dd>05/02/2027</dd></dl>","/bill"},"বুঝেছি"}};
    Notice n;
    for (size_t i=0;i<sizeof at/sizeof *at;i++) {
        assert(!portal_read(db,&s,at[i].day,&n) && n.months==1+(at[i].day>20270125) && n.bill==500*n.months && !n.extra);
        char *body=NULL;
        size_t size;
        FILE *f=open_memstream(&body,&size);
        assert(f && !portal_render_page(f,&n,&prefs,at[i].view,NULL) && !fclose(f));
        const char *words=strstr(body,"</style>");
        for (int k=0;k<5;k++) if (!strstr(words,at[i].want[k])) { fprintf(stderr,"%s\nnot in %s\n",at[i].want[k],words); abort(); }
        assert(!strstr(words,at[i].no));
        free(body);
    }
    n.months=0;
    assert(portal_render_page(stdout,&n,&prefs,PAGE_BRIEF,NULL)==BAD_INPUT);
    /* Many months: the oldest one by one, the rest in a line. */
    n.months=15; n.access=ALLOW_GRACE; n.left=9;
    char *body=NULL;
    size_t size;
    FILE *f=open_memstream(&body,&size);
    assert(f && !portal_render(f,&n,&prefs) && !fclose(f));
    assert(strstr(body,"26/10 থেকে 25/11") && !strstr(body,"26/11 থেকে") && strstr(body,"<dt>আরও ৪ মাস</dt><dd>৳2000</dd>"));
    free(body);
    /* 02/02: one month paid, one is left with the same last day. 08/02: all paid. */
    assert(!store_apply(db,2,1,2,20270202,PAY,600,DAILY,&e));
    assert(!portal_read(db,&s,20270202,&n) && n.access==ALLOW_GRACE && n.months==1 && n.bill==400 && n.credit==100 && n.due==20270205);
    /* 100 of 500 are six days of the month: paid up to 31/01, and no line for credit. */
    f=open_memstream(&body,&size);
    assert(f && !portal_render(f,&n,&prefs) && !fclose(f));
    assert(strstr(body,"<dt>01/02 থেকে 25/02</dt><dd>৳400</dd>") && !strstr(body,"জমা আছে"));
    free(body);
    assert(!store_apply(db,2,2,3,20270208,PAY,400,DAILY,&e));
    assert(!portal_read(db,&s,20270208,&n) && n.access==ALLOW && n.end==20270227 && n.left==19 && n.paid==400 && !n.months);
    Claim claim={.owner=2,.revision=2,.day=20270208,.at=1,.amount=400,.state=CLAIM_WAITS,.name="রহিম",.last="1234"};
    f=open_memstream(&body,&size);
    assert(f && !portal_render_claim(f,&n,&prefs,&claim,CLAIM_FOUND) && !fclose(f));
    assert(strstr(body,"<h1>বিল পরিশোধ হয়েছে</h1><p>ধন্যবাদ। আপনার ইন্টারনেট সংযোগ চালু আছে।</p><div class=trip>") && strstr(body,"<p><b>১৯</b>দিন</p><div><b>বাকি আছে</b><span>মেয়াদ শেষ</span><b>27/02/2027</b></div></div><hr><dl><dt>জমা হয়েছে</dt><dd>৳400</dd>"
        "<dt>বাকি</dt><dd>নেই</dd><dt>মেয়াদ</dt><dd>27/02/2027</dd></dl>"));
    free(body);
    puts("PASS pay next month: months, last day, expired page, partial payment and the paid page");
}

int main(int argc,char **argv)
{
    assert(argc==4);
    words();
    sqlite3 *db=NULL;
    assert(!store_open(argv[1],true,&db) && !registry_upgrade(db) && !portal_init(db));
    Plan p={20240228,28,1,500,0,false,false};
    assert(billing_grace_end(&p)==20240229);
    p.grace=INT_MAX;
    assert(billing_grace_end(&p)==-1);
    p.grace=-1;
    assert(!billing_grace_end(&p));
    p.grace=5;
    ChangeSet c={.customer=1,.request=1,.day=20240228,.change=ENROLL,.cap=2,.name="রিমা <img> {bill}",
                 .phone="01711112222",.plan=p};
    assert(!registry_change(db,&c));
    Station a={1,1,"02AB00000001"},b={1,2,"02AB00000002"};
    c.change=ATTACH;
    c.device=1;
    c.mac=a.mac;
    c.request=2;
    c.expected=1;
    assert(!registry_change(db,&c));
    c.device=2;
    c.mac=b.mac;
    c.request=3;
    c.expected=2;
    assert(!registry_change(db,&c));
    LeaseTable leases={0};
    FILE *source=tmpfile();
    assert(source && fputs("200 02:ab:00:00:00:01 192.0.2.2 * *\n",source)>=0);
    rewind(source);
    assert(lease_update(&leases,source,0xc0000201u,1,100)==LEASE_OK);
    assert(!fclose(source));
    Station resolved;
    uint8_t mac[]={2,0xab,0,0,0,1};
    assert(portal_resolve(db,&leases,101,0xc0000203u,mac,&resolved)==MISSING);
    assert(!portal_resolve(db,&leases,102,0xc0000202u,mac,&resolved));
    assert(resolved.owner==1 && resolved.device==1 && !strcmp(resolved.mac,a.mac));
    assert(portal_resolve(db,&leases,200,0xc0000202u,mac,&resolved)==MISSING && !resolved.owner);
    Notice n;
    assert(!portal_read(db,&a,20240228,&n) && n.access==ALLOW && *n.name);
    assert(portal_render(stdout,&n,&prefs)==BAD_INPUT);
    assert(!portal_read(db,&a,20240229,&n) && n.access==ALLOW_GRACE && n.pending && n.due==20240304);
    assert(n.end==20240228 && n.days==1 && n.left==4);
    assert(n.extra_days==1 && n.extra==17 && n.bill==517);
    settings_checks(db);
    assert(portal_ack(db,&a,20240229,&n)==STALE);
    assert(!portal_read(db,&a,20240229,&n) && n.settings_revision==2);
    prefs.grace_message="প্রথম লাইন\nদ্বিতীয় লাইন {bill}";
    FILE *f=fopen(argv[2],"wx");
    assert(f && !portal_render(f,&n,&prefs) && !fclose(f));
    assert(portal_ack(db,&b,20240229,&n)==STALE);
    Entry e;
    assert(!store_apply(db,1,0,1,20240229,PAY,125,AUTO,&e));
    assert(portal_ack(db,&a,20240229,&n)==STALE);
    assert(!portal_read(db,&a,20240229,&n) && n.pending && n.credit==125 && n.bill==392);
    assert(!portal_ack(db,&a,20240229,&n));
    assert(portal_ack(db,&a,20240229,&n)==STALE);
    assert(!sqlite3_close(db) && !store_open(argv[1],false,&db) && !portal_init(db));
    PortalSettings reloaded;
    assert(!portal_settings_read(db,&reloaded) && reloaded.revision==2);
    assert(!portal_read(db,&b,20240304,&n) && !n.pending && n.access==ALLOW_GRACE && n.days==5 && !n.left && n.extra==83);
    assert(!portal_read(db,&a,20240305,&n) && n.access==NOTICE_ONLY && !n.pending && n.days==6 && !n.left && n.extra_days==5 && n.bill==458);
    prefs.show_phone=true;
    prefs.support="javascript:alert(1)";
    assert(portal_render(stdout,&n,&prefs)==BAD_INPUT);
    prefs.support="";
    f=fopen(argv[3],"wx");
    assert(f && !portal_render(f,&n,&prefs) && !fclose(f));
    assert(!store_apply(db,1,1,2,20240305,PAY,375,PAID_END,&e));
    assert(!portal_read(db,&a,20240305,&n) && n.access==ALLOW);
    assert(!portal_read(db,&a,20240329,&n) && n.pending);
    assert(!store_policy(db,1,2,3,20240329,false,true));
    assert(portal_ack(db,&a,20240329,&n)==STALE);
    assert(!portal_read(db,&a,20240330,&n) && n.access==NOTICE_ONLY && n.due==20240329 && n.days==1);
    assert(n.extra_days==1 && n.extra==17 && n.bill==517);
    /* Switched off by hand, so the days without internet cost nothing. */
    assert(!portal_read(db,&a,20240402,&n) && n.extra_days==1 && n.bill==517);
    assert(!store_policy(db,1,3,4,20240330,true,true));
    assert(!portal_read(db,&a,20240330,&n) && n.access==DENY && *n.name);
    assert(portal_read(db,&a,20240329,&n)==CLOCK_BACK);
    later(db);
    c.change=DETACH;
    c.request=4;
    c.expected=3;
    c.day=20240330;
    assert(!registry_change(db,&c));
    assert(portal_read(db,&b,20240330,&n)==MISSING && !*n.phone);
    assert(!sqlite3_close(db));
    puts("PASS portal grace, replay, cross-device restart, renewal, expiry, blocked and detached");
}
