#define _GNU_SOURCE
#include "desk.h"
#include "json.h"
#include "page.h"
#include "screens.h"
#include "telegram.h"
#include <inttypes.h>
#include <openssl/rand.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>

#define N PRId64
enum { DRAFT_SECONDS=600, PEOPLE_MOST=20000, SHOWN=8, HERE_MOST=600, DEVICES_MOST=512, POST_SECONDS=20 };
enum Filter { ALL, DUE, OVER, OFF, FOUND };
enum Form { NOTHING, PAYMENT, REVERSAL, LATER, TERMS, SPEED, PERSON, DEVICE, CODE, CLOSING, NEW };
enum Input { SEARCH, AMOUNT, REFERENCE, UNTIL, FEE, END, GRACE_DAYS, MBIT, MAC, NAME, PHONE, CAP, KHID, GUEST };

/* What is being filled in now. It is only here: after a restart or ten minutes
 * the buttons of an old message change nothing. The serial number is in every
 * such button, so that one of an earlier form is not taken for this one. It
 * begins somewhere else after every start. */
static struct {
    unsigned serial;
    unsigned look;              /* counts the changes, so that Confirm only takes what was on the screen */
    int64_t at;                 /* when it was last touched */
    enum Form form;
    enum Input input;
    int64_t owner;
    int step;                   /* 0 choosing, 1 asks for the confirmation */
    char who[NAME_MOST+1];
    Details profile;
    /* Payments */
    int op,months;
    int64_t amount,credit,revision,replaced,fee,overdue;
    bool waive,promised;
    char method[8],reference[REFERENCE_MOST+1];
    Booking entry;
    /* Pay next month */
    Promise promise;
    Later later;
    int until;
    bool touched;
    /* Plan, speed, profile */
    Terms old,terms;
    Speed speed,had;
    bool upload;
    char name[NAME_MOST+1],phone[PHONE_MOST+1];
    int cap;
    /* Devices */
    int64_t device;
    char mac[13],previous[13],nick[NICK];
    char code[7],had_code[7];
    Closing closing;
} d;

static struct {
    int64_t chat,message;       /* the menu that is changed in place */
    enum Filter filter;         /* the list that Back leads to */
    int page;
    char query[128],notice[600];
    bool listed,ended,keep;     /* keep: what is on the screen stays */
    unsigned done;              /* the form that was saved last */
    int64_t claim[3];           /* the payment to check that was answered last */
} ui;

static Person *people;
static int people_count;
static Near here[HERE_MOST];
static int here_count;

static int64_t moment(void)
{
    struct timespec t;
    return clock_gettime(CLOCK_BOOTTIME,&t) ? 0 : t.tv_sec;
}

static void forget(void)
{
    unsigned serial=d.serial+1;
    if (!d.serial) {
        if (RAND_bytes((unsigned char *)&serial,sizeof serial)!=1) serial=(unsigned)moment();
        serial=serial%1000000000+1;
    }
    memset(&d,0,sizeof d);
    d.serial=serial;
}

/* The form was saved. A second tap on its button is not worth a word. */
static void finished(void)
{
    ui.done=d.serial;
    forget();
}

void screens_forget(void)
{
    forget();
    memset(&ui,0,sizeof ui);
    free(people);
    people=NULL;
    people_count=0;
}

static void begin(enum Form form,int64_t owner)
{
    forget();
    d.form=form;
    d.owner=owner;
    d.at=moment();
}

static bool alive(void) { return d.form!=NOTHING && moment()-d.at<DRAFT_SECONDS; }

__attribute__((format(printf,1,2))) static void notice(const char *format,...)
{
    va_list args;
    va_start(args,format);
    vsnprintf(ui.notice,sizeof ui.notice,format,args);
    va_end(args);
}

/* A button of the form. */
#define PICK(look,label,...) key(look,label,"~%u:" __VA_ARGS__)

static void title(const char *name,const char *who)
{
    if (*ui.notice) say("⚠️ %s\n\n",ui.notice);
    *ui.notice=0;
    say("<b>%s</b>",name);
    if (who) say(" · %s",html(*who ? who : "Unnamed customer"));
    say("\n\n");
}

static void failed(int rc,int64_t owner)
{
    page_new();
    *ui.notice=0;
    if (rc==LOCKED) {
        ui.ended=true;
        say("The bot was signed out, because the panel password is a new one.\n\nOpen the panel, System, Telegram bot, and connect it again.");
        return;
    }
    say(rc==GONE ? "This is no longer there." : rc==CLOCKLESS ? "The router does not know the time yet. Try again in a few minutes." :
        rc==REFUSED ? "The router did not accept this. The details may have changed meanwhile." : "The router did not answer. Try again.");
    if (owner && rc!=GONE) key(PLAIN,"Open customer","c:%" N,owner);
    key(PLAIN,"Menu","h");
}

/* After a request that saves. Everything but LOST came before anything was written. */
static const char *unsaved(int rc)
{
    return rc==CLOCKLESS ? "Nothing was saved. The router does not know the time yet." :
        rc==FULL ? "Nothing was saved. The router has too little free storage." :
        rc==GONE ? "Nothing was saved. This customer no longer exists." :
        "Nothing was saved. The details changed meanwhile. Look at them again.";
}

static void lost(int64_t owner)
{
    page_new();
    say("<b>Please check</b>\n\nThe answer of the router was lost, so this may or may not be saved. Open the customer and look before you do it again.");
    if (owner) key(MAIN,"Open customer","c:%" N,owner);
    key(PLAIN,"Menu","h");
}

static void saved(const char *what,int64_t owner,const char *who)
{
    page_new();
    say("✅ <b>%s</b>\n%s · %s",what,html(*who ? who : "Unnamed customer"),khid(owner));
}

static void after(int64_t owner)
{
    key(MAIN,"Open customer","c:%" N,owner);
    key(PLAIN,"Menu","h");
    finished();
}

/* ---- Customers ---- */

static int by_end(const void *a,const void *b)
{
    const Person *x=a,*y=b;
    return x->end!=y->end ? (x->end>y->end)-(x->end<y->end) : (x->id>y->id)-(x->id<y->id);
}

static int read_people(void)
{
    Person one;
    int64_t last=0;
    int room=0,rc;
    free(people);
    people=NULL;
    people_count=0;
    while ((rc=desk_next(last,&one))==DONE && people_count<PEOPLE_MOST) {
        if (people_count==room) {
            Person *more=realloc(people,(size_t)(room=room ? room*2 : 64)*sizeof *more);
            if (!more) return LOST;
            people=more;
        }
        people[people_count++]=one;
        last=one.id;
    }
    return rc==GONE ? DONE : rc;
}

static bool chosen(const Person *p,enum Filter f,const char *query)
{
    if (f==DUE) return !strcmp(p->state,"Grace");
    if (f==OVER) return !strcmp(p->state,"Expired");
    if (f==OFF) return !strcmp(p->state,"Blocked");
    if (f==ALL) return true;
    int64_t id=read_khid(query,true);
    if (id && id==p->id) return true;
    /* With KH in front it can only be the number. */
    if (read_khid(query,false)) return false;
    char digits[40],phone[PHONE_MOST+1];
    size_t n=0,m=0;
    bool numeric=true;
    for (const char *s=query;*s;s++) {
        if (*s>='0' && *s<='9') { if (n<sizeof digits-1) digits[n++]=*s; }
        else if (!strchr("+- ().",*s)) numeric=false;
    }
    digits[n]=0;
    for (const char *s=p->phone;*s;s++) if (*s>='0' && *s<='9') phone[m++]=*s;
    phone[m]=0;
    return (numeric && n>=3 && strstr(phone,digits)) || strcasestr(p->name,query);
}

static int count_of(enum Filter f)
{
    int n=0;
    for (int i=0;i<people_count;i++) n+=chosen(people+i,f,"");
    return n;
}

static void home(void)
{
    Report claim;
    int left=0,rc=read_people();
    if (rc!=DONE) { failed(rc,0); return; }
    int waiting=desk_claim(0,&claim,&left)==DONE ? left+1 : 0;
    forget();
    ui.listed=false;
    page_new();
    title("Kahaf OS",NULL);
    say("%d customer%s · %d due",people_count,people_count==1 ? "" : "s",count_of(DUE));
    if (waiting) say(" · %s to check",waiting==1 ? "1 payment" : mix("%d%s payments",waiting>5 ? 5 : waiting,waiting>5 ? "+" : ""));
    say("\n\nType a name, phone or KH number, or choose:");
    key(PLAIN,"All customers","l:%d:0",ALL);
    key(PLAIN,mix("Due · %d",count_of(DUE)),"l:%d:0",DUE);
    row();
    key(PLAIN,mix("Expired · %d",count_of(OVER)),"l:%d:0",OVER);
    key(PLAIN,mix("Turned off · %d",count_of(OFF)),"l:%d:0",OFF);
    row();
    key(PLAIN,mix("Payments to check · %d%s",waiting>5 ? 5 : waiting,waiting>5 ? "+" : ""),"q:0");
    row();
    key(MAIN,"Add customer","+");
}

static void card(int64_t id);

static void list(enum Filter f,int page)
{
    static const char *const names[]={"All customers","Due","Expired","Turned off","Search"};
    int rc=read_people(),found=0;
    if (rc!=DONE) { failed(rc,0); return; }
    forget();
    if (f==DUE || f==OVER) qsort(people,(size_t)people_count,sizeof *people,by_end);
    for (int i=0;i<people_count;i++) if (chosen(people+i,f,ui.query)) people[found++]=people[i];
    if (f==FOUND && found==1) { card(people[0].id); return; }
    int pages=found ? (found+SHOWN-1)/SHOWN : 1;
    if (page<0 || page>=pages) page=pages-1;
    ui.listed=true;
    ui.filter=f;
    ui.page=page;
    page_new();
    title(names[f],f==FOUND ? ui.query : NULL);
    if (!found) say(f==FOUND ? "Nobody has this name, phone or number." : "Nobody is on this list.");
    else say("%d customer%s",found,found==1 ? "" : "s");
    if (pages>1) say(" · page %d of %d",page+1,pages);
    for (int i=page*SHOWN;i<found && i<(page+1)*SHOWN;i++) {
        const Person *p=people+i;
        Quote q;
        const char *name=*p->name ? p->name : "Unnamed customer",*more="";
        if ((f==DUE || f==OVER) && p->fee && desk_quote(p->id,1,true,false,&q)==DONE) more=mix(" · %s",taka(q.amount));
        else if (f==ALL || f==FOUND) more=!strcmp(p->state,"Grace") ? " · Due" : !strcmp(p->state,"Expired") ? " · Expired" :
            !strcmp(p->state,"Blocked") ? " · Off" : !p->fee ? " · Free" : "";
        key(PLAIN,mix("%s · %s%s",name,khid(p->id),more),"c:%" N,p->id);
        row();
    }
    if (page) key(PLAIN,"‹ Previous","l:%d:%d",f,page-1);
    if (page+1<pages) key(PLAIN,"Next ›","l:%d:%d",f,page+1);
    row();
    if (!found && f==FOUND) key(MAIN,"Add customer","+");
    key(PLAIN,"‹ Back","h");
}

static const char *rate(int64_t v) { return v ? mix("%" N,v) : "Unlimited"; }
static const char *rate_unit(int64_t v) { return v ? mix("%" N " Mbps",v) : "Unlimited"; }

static const Near *near_of(const char *mac)
{
    for (int i=0;i<here_count;i++) if (!strcmp(here[i].mac,mac)) return here+i;
    return NULL;
}

static const char *months_text(int64_t n) { return mix("%" N " month%s",n,n==1 ? "" : "s"); }

static void card(int64_t id)
{
    Person p;
    Terms t;
    Speed s;
    Quote q={0};
    Promise promise;
    int rc=desk_person(id,&p),online=0;
    if (rc==DONE) rc=desk_terms(id,&t);
    if (rc==DONE) rc=desk_speed(id,&s);
    if (rc!=DONE) { failed(rc,0); return; }
    bool near=desk_near(here,HERE_MOST,&here_count)==DONE,priced=t.fee && desk_quote(id,1,true,false,&q)==DONE;
    bool later=t.fee && desk_promise(id,&promise)==DONE;
    for (int i=0;near && i<here_count;i++) online+=here[i].owner==id && here[i].state==1;
    forget();
    const char *state=p.state;
    bool due=!strcmp(state,"Grace") || !strcmp(state,"Expired");
    page_new();
    if (*ui.notice) say("⚠️ %s\n\n",ui.notice);
    *ui.notice=0;
    say("<b>%s</b> · %s\n",html(*p.name ? p.name : "Unnamed customer"),khid(id));
    if (*p.phone) say("%s\n",html(p.phone));
    say("\n");
    line("Status","%s",!strcmp(state,"Blocked") ? "Turned off" : later ? "Pays next month" : !strcmp(state,"Grace") ? "Due, still online" : state);
    if (t.fee) {
        line("Monthly fee","%s",taka(t.fee));
        line("Paid through","%s",date(t.end));
        if (later) {
            line("Due now","%s (%s)",taka(promise.due),months_text(promise.months));
            line(promise.on ? "Internet until" : "Turned off after","%s",date(promise.last));
        } else if (due && priced) line("Due today","%s",taka(q.amount));
        if (t.credit) line("Credit","%s",taka(t.credit));
    }
    line("Speed","%s",s.down==s.up ? rate_unit(s.down) : mix("%s / %s Mbps",rate(s.down),rate(s.up)));
    if (near) line("Devices","%" N ", %d online",p.devices,online);
    else line("Devices","%" N,p.devices);
    if (priced) {
        key(GOOD,mix("Pay %s",taka(q.amount)),"p:%" N,id);
        if (due) key(PLAIN,"Pay next month","n:%" N,id);
        row();
    }
    key(PLAIN,"Plan and access","a:%" N,id);
    key(PLAIN,"Speed","s:%" N,id);
    row();
    key(PLAIN,mix("Devices · %" N,p.devices),"d:%" N ":0",id);
    key(PLAIN,"Profile","f:%" N,id);
    row();
    key(PLAIN,"Payment history","y:%" N ":0",id);
    key(PLAIN,"Data usage","g:%" N ":2:0",id);
    row();
    key(t.blocked ? GOOD : BAD,t.blocked ? "Turn on" : "Turn off","b:%" N ":%d",id,!t.blocked);
    key(PLAIN,"More","m:%" N,id);
    row();
    if (ui.listed) key(PLAIN,"‹ Back","l:%d:%d",ui.filter,ui.page);
    else key(PLAIN,"‹ Back","h");
}

static void more(int64_t id)
{
    Terms t;
    Details p;
    int rc=desk_profile(id,&p);
    if (rc==DONE) rc=desk_terms(id,&t);
    if (rc!=DONE) { failed(rc,0); return; }
    forget();
    page_new();
    title("More",p.name);
    say("%s",khid(id));
    if (!t.fee) { key(PLAIN,"Guest code","v:%" N,id); row(); }
    key(BAD,"Delete customer","x:%" N,id);
    row();
    key(PLAIN,"‹ Back","c:%" N,id);
}

/* Name and version of the customer a form is about. */
static int who(void)
{
    int rc=desk_profile(d.owner,&d.profile);
    if (rc==DONE) strcpy(d.who,d.profile.name);
    return rc;
}

/* ---- Payments ---- */

static void draw_payment(void)
{
    static const char *const methods[]={"Cash","bKash","Nagad","Bank","Other"};
    const Booking *e=&d.entry;
    int rc=desk_review_payment(d.owner,d.revision,d.amount,d.op,d.waive,d.method,d.reference,&d.entry);
    if (rc==LOCKED) { failed(rc,0); return; }
    bool ok=rc==DONE;
    page_new();
    if (!ok && !*ui.notice) {
        if (rc==REFUSED) notice(d.amount ? "This amount is not possible, or the account changed meanwhile." : "Choose the months or type an amount.");
        else notice("%s",rc==CLOCKLESS ? "The router does not know the time yet." : "The router did not answer. Try again.");
    }
    title(d.op==PAY ? "Pay" : mix("Correct #%" N,d.replaced),d.who);
    int64_t left=d.promised && d.promise.due>d.amount ? d.promise.due-d.amount : 0,extra=0;
    if (ok && d.op==PAY && !d.promised && e->months) extra=d.credit+d.amount-e->months*e->fee-e->credit;
    line("Amount","%s%s",taka(d.amount),!ok || !e->months ? "" : extra>0 ? mix(" (%s + %s for overdue days)",months_text(e->months),taka(extra)) :
        mix(" (%s)",months_text(e->months)));
    if (d.credit && d.op==PAY) line("Credit used from before","%s",taka(d.credit));
    line("Method","%s",d.method);
    line("Reference","%s",*d.reference ? html(d.reference) : "none");
    if (ok) {
        if (left) {
            line("Still due","%s",taka(left));
            line(d.promise.on ? "Turns off after" : "Turned off after","%s",date(d.promise.last));
        } else line(e->months ? "New expiry" : "Expiry stays","%s",date(e->end));
        if (e->credit) line("Credit left","%s",taka(e->credit));
        if (!e->months && !d.promised) {
            int64_t need=d.op==PAY ? d.fee+(d.waive ? 0 : d.overdue)-d.credit-d.amount : 0;
            say("Not enough for a month, so the money waits as credit.%s\n",need>0 ? mix(" %s more is needed.",taka(need)) : "");
        }
    }
    say(d.input==REFERENCE ? "\n<b>Type the reference now</b>, for example the TrxID." : "\nChoose the months, or type another amount.");
    if (d.op==PAY) {
        int m=d.promised ? d.promise.months : 0,choice[4]={1,m ? m : 3,m ? m+2 : 6,m ? m+5 : 12};
        for (int i=m==1 ? 1 : 0;i<4;i++)
            PICK(PLAIN,mix("%s%d%s",d.months==choice[i] ? "✓ " : "",choice[i],i==(m==1) ? choice[i]==1 ? " month" : " months" : ""),"m:%d",d.serial,choice[i]);
        row();
    }
    for (int i=0;i<5;i++) {
        PICK(PLAIN,mix("%s%s",strcmp(d.method,methods[i]) ? "" : "✓ ",methods[i]),"w:%d",d.serial,i);
        if (i==2) row();
    }
    PICK(PLAIN,"Reference","r",d.serial);
    row();
    if (d.op==PAY && !d.promised && (d.overdue || d.waive)) {
        PICK(PLAIN,d.waive ? "✓ Without overdue days" : "Without overdue days","f",d.serial);
        row();
    }
    if (ok) { PICK(GOOD,mix("Confirm %s",taka(d.amount)),"ok:%u",d.serial,d.look); row(); }
    key(PLAIN,"‹ Back",d.op==PAY ? "c:%" N : "y:%" N ":0",d.owner);
}

/* The money for so many months, all that is due included. */
static int price(int months)
{
    Quote q;
    if (d.promised && months<d.promise.months) d.amount=months*d.promise.fee-d.credit;
    else {
        int rc=desk_quote(d.owner,d.promised ? months-d.promise.months+1 : months,true,d.waive,&q);
        if (rc!=DONE) return rc;
        d.amount=q.amount;
    }
    d.months=months;
    return DONE;
}

static void payment(int64_t id)
{
    begin(PAYMENT,id);
    int rc=who();
    if (rc==DONE) rc=desk_entry(id,0,&d.entry);
    if (rc!=DONE) { failed(rc,0); return; }
    d.op=PAY;
    d.input=AMOUNT;
    d.revision=d.entry.revision;
    d.credit=d.entry.credit;
    d.promised=desk_promise(id,&d.promise)==DONE;
    strcpy(d.method,"Cash");
    if ((rc=price(d.promised ? d.promise.months : 1))!=DONE) { failed(rc,id); return; }
    d.fee=d.entry.fee;
    /* What a month costs today is more than its price by the days since the end. */
    if (!d.promised && d.amount+d.credit>d.fee) d.overdue=d.amount+d.credit-d.fee;
    draw_payment();
}

/* Only the last entry can be corrected or taken back. */
static int last_payment(int64_t id,int64_t revision)
{
    int rc=who();
    if (rc==DONE) rc=desk_entry(id,0,&d.entry);
    if (rc==DONE && (d.entry.revision!=revision || (d.entry.op!=PAY && d.entry.op!=CORRECT))) rc=REFUSED;
    d.revision=d.replaced=revision;
    return rc;
}

static void correction(int64_t id,int64_t revision)
{
    begin(PAYMENT,id);
    int rc=last_payment(id,revision);
    if (rc==DONE) rc=desk_note(id,revision,d.method,d.reference);
    if (rc!=DONE) { failed(rc,id); return; }
    if (!*d.method) strcpy(d.method,"Cash");
    d.op=CORRECT;
    d.input=AMOUNT;
    d.amount=d.entry.amount;
    draw_payment();
}

static void draw_reversal(void)
{
    int rc=desk_review_payment(d.owner,d.revision,0,UNDO,false,"","",&d.entry);
    if (rc!=DONE) { failed(rc,d.owner); return; }
    page_new();
    title(mix("Reverse #%" N "?",d.replaced),d.who);
    line("Takes back","%s",taka(d.amount));
    line("Expiry","%s",date(d.entry.end));
    line("Credit","%s",taka(d.entry.credit));
    say("\nThe receipt stays in the history, marked as reversed.");
    PICK(BAD,mix("Reverse %s",taka(d.amount)),"ok:%u",d.serial,d.look);
    row();
    key(PLAIN,"‹ Back","y:%" N ":0",d.owner);
}

static void reversal(int64_t id,int64_t revision)
{
    begin(REVERSAL,id);
    int rc=last_payment(id,revision);
    if (rc!=DONE) { failed(rc,id); return; }
    d.op=UNDO;
    d.amount=d.entry.amount;
    draw_reversal();
}

static bool same_entry(const Booking *a,const Booking *b)
{
    return a->revision==b->revision && a->op==b->op && a->amount==b->amount && a->months==b->months && a->credit==b->credit &&
        a->fee==b->fee && a->base==b->base && a->end==b->end;
}

static void settle(void)
{
    Booking again,receipt;
    /* The review of the worker lasts a minute, and a new day can change the bill. */
    int rc=desk_review_payment(d.owner,d.revision,d.amount,d.op,d.waive,d.method,d.reference,&again);
    if (rc==LOCKED) { failed(rc,0); return; }
    if (rc==DONE && !same_entry(&again,&d.entry)) {
        notice("The bill changed since this was shown. Look at it again.");
        if (d.op==UNDO) draw_reversal();
        else draw_payment();
        return;
    }
    if (rc==DONE && (rc=desk_save_payment(d.owner,&again,&receipt))==LOST) { lost(d.owner); finished(); return; }
    if (rc!=DONE) {
        notice("%s",unsaved(rc==LOST ? REFUSED : rc));
        card(d.owner);
        return;
    }
    saved(d.op==PAY ? "Payment saved" : d.op==CORRECT ? "Payment corrected" : "Payment reversed",d.owner,d.who);
    say("\n\n");
    if (d.op!=UNDO) line("Amount","%s, %s",taka(receipt.amount),d.method);
    line("Paid through","%s",date(receipt.end));
    if (receipt.credit) line("Credit","%s",taka(receipt.credit));
    line("Receipt","#%" N,receipt.revision);
    after(d.owner);
}

static void history(int64_t id,int64_t before)
{
    Details p;
    Booking e;
    char method[8],reference[REFERENCE_MOST+1];
    int rc=desk_profile(id,&p),n=0;
    if (rc!=DONE) { failed(rc,0); return; }
    forget();
    page_new();
    title("Payment history",p.name);
    int64_t latest=0,older=before,above=0;
    bool can=false;
    for (;n<SHOWN;n++) {
        rc=desk_entry(id,older,&e);
        if (rc!=DONE) { failed(rc,id); return; }
        if (!e.revision) break;
        if (!n && !before) { latest=e.revision; can=e.op==PAY || e.op==CORRECT; }
        say("#%" N " · %s · ",e.revision,date(e.day));
        if (e.op==PAY || e.op==CORRECT) {
            say("%s",taka(e.amount));
            if (desk_note(id,e.revision,method,reference)==DONE && *method) say(" · %s%s%s",method,*reference ? " · " : "",html(reference));
            if (above==CORRECT || above==UNDO) say(above==UNDO ? " · reversed" : " · replaced");
        } else if (e.op==UNDO) say("Reversed #%" N,e.revision-1);
        else say(e.op==5 ? "Receipt deleted" : "Plan changed");
        above=e.op;
        say("\n");
        older=e.revision;
        if (older==1) { n++; break; }
    }
    if (!n) say("No payments yet.");
    if (can) {
        key(PLAIN,mix("Correct #%" N,latest),"z:%" N ":%" N,id,latest);
        key(BAD,mix("Reverse #%" N,latest),"u:%" N ":%" N,id,latest);
        row();
    }
    if (before) key(PLAIN,"Newest","y:%" N ":0",id);
    if (n==SHOWN && older>1) key(PLAIN,"Older","y:%" N ":%" N,id,older);
    row();
    key(PLAIN,"‹ Back","c:%" N,id);
}

/* ---- Pay next month ---- */

static int later_end(int end,int months,int anchor) { return month_shift(end,months,anchor); }

static void draw_later(void)
{
    int today=d.profile.today,first=0,second=0,rc;
    bool usual=!d.until,stop=d.until && d.until<today,same=d.promised && d.promise.on && d.until==d.promise.last;
    rc=same ? DONE : desk_later(d.owner,d.old.revision,d.until,&d.later);
    /* The router counts the months since the end. The first proposal follows that count. */
    if (rc==DONE && !same && !usual && !stop && !d.touched && d.later.months &&
        (d.later.end!=d.promise.end || d.later.months!=(d.promise.months ? d.promise.months : 1))) {
        d.touched=true;
        d.promise.end=d.later.end;
        d.promise.months=d.later.months;
        d.promise.anchor=d.later.anchor;
        if (!(d.promised && d.promise.on)) d.until=later_end(d.later.end,d.later.months,d.later.anchor);
        rc=desk_later(d.owner,d.old.revision,d.until,&d.later);
    }
    if (rc==LOCKED) { failed(rc,0); return; }
    first=later_end(d.promise.end,d.promise.months>1 ? d.promise.months : 1,d.promise.anchor);
    second=later_end(first/100*100+1,0,31);
    page_new();
    if (rc!=DONE && !*ui.notice) notice("%s",rc==REFUSED ? "The router did not accept this day. Choose another one." : "The router did not answer. Try again.");
    title(stop ? "Turn off now" : usual ? "Usual grace days" : "Pay next month",d.who);
    if (!usual && !stop) line("Internet until","%s",date(d.until));
    if (same) say("This is the day that is set now.\n");
    else if (rc==DONE && usual) {
        line("Internet until","%s",d.later.last ? date(d.later.last) : "no last day");
        line("Due now, with the overdue days","%s",taka(d.later.due));
    } else if (rc==DONE) {
        line("Due now",  "%s (%s)",taka(d.later.due),months_text(d.later.months));
        if (d.later.from && !stop) line(mix("From %s",date(d.later.from)),"%s (%s)",taka(d.later.then),months_text(d.later.months+1));
    }
    say(stop ? "\nThe internet goes off now. A payment turns it on again." : usual ? "\nThe agreement ends and the overdue days are charged again." :
        "\nThe internet stays on until this day. Choose a day, or type one like 5/2.");
    if (!stop && !usual) {
        const int days[]={first,second};
        for (int i=0;i<2;i++) if (days[i]>=today && (!i || days[1]!=days[0]) && day_between(today,days[i])<=366)
            PICK(PLAIN,mix("%s%.5s",days[i]==d.until ? "✓ " : "",date(days[i])),"d:%d",d.serial,days[i]);
        if (d.until!=first && d.until!=second) PICK(PLAIN,mix("✓ %.5s",date(d.until)),"d:%d",d.serial,d.until);
        row();
    }
    if (rc==DONE && !same) { PICK(stop ? BAD : GOOD,stop ? "Turn off now" : "Confirm","ok:%u",d.serial,d.look); row(); }
    if (d.promised && !stop && !usual) {
        PICK(PLAIN,"Usual grace days","d:0",d.serial);
        if (d.promise.on) PICK(BAD,"Turn off now","d:%d",d.serial,day_shift(today,-1));
        row();
    }
    key(PLAIN,"‹ Back",stop || usual ? "n:%" N : "c:%" N,d.owner);
}

static void later(int64_t id)
{
    begin(LATER,id);
    int rc=who();
    if (rc==DONE) rc=desk_terms(id,&d.old);
    if (rc!=DONE) { failed(rc,0); return; }
    d.input=UNTIL;
    d.promised=desk_promise(id,&d.promise)==DONE;
    if (!d.promised) d.promise=(Promise){.end=(int)d.old.end,.months=1,.anchor=(int)d.old.end%100};
    int today=d.profile.today,first=later_end(d.promise.end,d.promise.months>1 ? d.promise.months : 1,d.promise.anchor);
    if (first<today) first=later_end(first/100*100+1,0,31);
    d.until=d.promised && d.promise.on ? d.promise.last : first>=today ? first : day_shift(today,7);
    draw_later();
}

static void agree(void)
{
    Later again;
    int rc=desk_later(d.owner,d.old.revision,d.until,&again);
    if (rc==LOCKED) { failed(rc,0); return; }
    if (rc==DONE && (again.end!=d.later.end || again.last!=d.later.last || again.months!=d.later.months || again.due!=d.later.due)) {
        notice("The bill changed since this was shown. Look at it again.");
        draw_later();
        return;
    }
    if (rc==DONE && (rc=desk_save(d.owner,again.token))==LOST) { lost(d.owner); finished(); return; }
    if (rc!=DONE) { notice("%s",unsaved(rc==LOST ? REFUSED : rc)); card(d.owner); return; }
    bool stop=d.until && d.until<d.profile.today;
    saved(!d.until ? "Back to the usual grace days" : stop ? "The internet is off" : "Saved",d.owner,d.who);
    if (d.until && !stop) say("\nInternet until %s",date(again.last));
    after(d.owner);
}

/* ---- Payments to check ---- */

static void claims(int64_t past)
{
    Report c;
    Person p;
    int left,rc=desk_claim(past,&c,&left);
    /* Behind the last one it begins again. */
    if (rc==GONE && past) rc=desk_claim(0,&c,&left);
    forget();
    if (rc!=DONE && rc!=GONE) { failed(rc,0); return; }
    page_new();
    if (rc==GONE) {
        title("Payments to check",NULL);
        say("Nothing to check now.");
        key(PLAIN,"‹ Back","h");
        return;
    }
    title("Payment to check",NULL);
    say("<b>%s</b> · %s\n",html(*c.customer ? c.customer : "Unnamed customer"),khid(c.owner));
    line("Says paid","%s, last 4 digits %s",taka(c.amount),html(c.last));
    if (*c.tx) line("Transaction ID","%s%s",html(c.tx),c.repeated ? " · already used for another payment" : "");
    if (*c.name) line("Name written","%s",html(c.name));
    if (c.at>0) {
        time_t at=(time_t)c.at+6*3600;
        struct tm t;
        char when[40]="";
        if (gmtime_r(&at,&t)) strftime(when,sizeof when,"%d/%m, %I:%M %p",&t);
        line("Time","%s",when);
    }
    line("Due that day","%s",taka(c.due));
    if (c.refusals) line("Not found before","%d×",c.refusals);
    bool less=c.amount<c.due;
    say("\nCompare it with the message on your phone.");
    if (less) say(c.later ? " It is less than what is due and clears the oldest months." : " It is less than what is due, so it waits as credit.");
    bool grace=c.grace || (desk_person(c.owner,&p)==DONE && !strcmp(p.state,"Grace"));
    key(less ? PLAIN : GOOD,less ? mix("Received %s",taka(c.amount)) : grace ? "Received, renew" : "Received, turn on","qy:%" N ":%" N ":%" N,c.owner,c.revision,c.at);
    row();
    key(BAD,"Not found","qn:%" N ":%" N ":%" N,c.owner,c.revision,c.at);
    key(PLAIN,"Open customer","c:%" N,c.owner);
    row();
    if (left) key(PLAIN,"Next ›","q:%" N,c.owner);
    key(PLAIN,"‹ Back","h");
}

static void claim_answer(bool received,int64_t owner,int64_t revision,int64_t at)
{
    Report c;
    Booking review,receipt;
    bool known;
    if (ui.claim[0]==owner && ui.claim[1]==revision && ui.claim[2]==at) { ui.keep=true; return; }
    int rc=desk_claim(owner-1,&c,NULL);
    if (rc==GONE || (rc==DONE && (c.owner!=owner || c.revision!=revision || c.at!=at))) {
        notice("That request was already settled.");
        claims(0);
        return;
    }
    if (rc!=DONE) { failed(rc,0); return; }
    if (!received) {
        rc=desk_refuse(&c,&known);
        if (rc==LOST) { lost(owner); return; }
        if (rc!=DONE) { failed(rc,owner); return; }
        page_new();
        say("<b>%s</b> · %s\n\n%s",html(c.customer),khid(owner),known ? "The customer now sees that the money was not found." : "This request was already settled.");
    } else {
        bool less=c.amount<c.due;
        rc=desk_review_payment(owner,revision,c.amount,PAY,false,desk_way(c.method),mix("Bangla QR %s%s%s",c.last,*c.tx ? " " : "",c.tx),&review);
        if (rc==DONE && (less ? review.months && !c.later : !review.months)) rc=REFUSED;
        if (rc==DONE && (rc=desk_save_payment(owner,&review,&receipt))==LOST) { lost(owner); return; }
        if (rc==REFUSED) {
            notice("Nothing was saved. The account changed since the request. Use Pay instead.");
            card(owner);
            return;
        }
        if (rc!=DONE) { failed(rc,owner); return; }
        saved("Payment saved",owner,c.customer);
        say("\n\n");
        line("Amount","%s",taka(receipt.amount));
        line("Paid through","%s",date(receipt.end));
        if (receipt.credit) line("Credit","%s",taka(receipt.credit));
        line("Receipt","#%" N,receipt.revision);
    }
    ui.claim[0]=owner;
    ui.claim[1]=revision;
    ui.claim[2]=at;
    if (desk_claim(0,&c,NULL)==DONE) { key(PLAIN,"Next payment to check","q:0"); row(); }
    key(MAIN,"Open customer","c:%" N,owner);
    key(PLAIN,"Menu","h");
}

/* ---- Plan and access ---- */

static const char *fee_text(int64_t fee) { return fee ? taka(fee) : "Free"; }
static const char *grace_text(int64_t days) { return days<0 ? "Unlimited" : mix("%" N " day%s",days,days==1 ? "" : "s"); }

static int begin_terms(int64_t id)
{
    begin(TERMS,id);
    int rc=who();
    if (rc==DONE) rc=desk_terms(id,&d.old);
    d.terms=d.old;
    return rc;
}

static void draw_terms(void)
{
    const Terms *a=&d.old,*b=&d.terms;
    page_new();
    if (d.step) {
        bool off=b->blocked && !a->blocked,on=!b->blocked && a->blocked;
        title(off ? "Turn off?" : on ? "Turn on?" : "Change the plan?",d.who);
        if (a->fee!=b->fee) line("Monthly fee","%s → %s",fee_text(a->fee),fee_text(b->fee));
        if (a->end!=b->end) line("Paid through","%s → %s",date(a->end),date(b->end));
        if (a->grace!=b->grace && b->fee) line("Grace","%s → %s",grace_text(a->grace),grace_text(b->grace));
        if (a->forced!=b->forced) say(b->forced ? "The customer counts as <b>expired</b> from now on.\n" : "The customer is <b>no longer</b> marked as expired.\n");
        if (off) say("The internet of this customer goes off until you turn it on again.\n");
        if (on) say("The customer has internet again, if the plan allows it.\n");
        say("\nAfter this the last payment can no longer be corrected or reversed.");
        PICK(off || (b->forced && !a->forced) ? BAD : GOOD,off ? "Turn off" : on ? "Turn on" : "Confirm","ok:%u",d.serial,d.look);
        row();
        key(PLAIN,"‹ Back",d.touched ? "a:%" N : "c:%" N,d.owner);
        return;
    }
    title("Plan and access",d.who);
    if (d.input==FEE) {
        say("Monthly fee now: <b>%s</b>\n\nChoose, or type the taka.",fee_text(a->fee));
        const int fees[]={500,700,1000,0};
        for (int i=0;i<4;i++) PICK(PLAIN,mix("%s%s",a->fee==fees[i] ? "✓ " : "",fee_text(fees[i])),"fee:%d",d.serial,fees[i]);
    } else if (d.input==END) {
        int today=d.profile.today;
        const int days[]={today,later_end(today/100*100+1,0,31),day_shift(month_shift(today,1,today%100),-1)};
        say("Paid through now: <b>%s</b>\n\nChoose, or type a date like 25/1/2027.",date(a->end));
        for (int i=0;i<3;i++) if (!i || (days[i]!=days[0] && (i==1 || days[2]!=days[1]))) PICK(PLAIN,date(days[i]),"end:%d",d.serial,days[i]);
    } else if (d.input==GRACE_DAYS) {
        say("Grace now: <b>%s</b>\n\nHow long the internet stays on after the paid through date. Choose, or type the days.",grace_text(a->grace));
        const int days[]={0,3,5,7,10,-1};
        for (int i=0;i<6;i++) { PICK(PLAIN,mix("%s%s",a->grace==days[i] ? "✓ " : "",grace_text(days[i])),"grace:%d",d.serial,days[i]); if (i==2) row(); }
    }
    if (d.input!=SEARCH) { row(); key(PLAIN,"‹ Back","a:%" N,d.owner); return; }
    say("Tap what you want to change.");
    PICK(PLAIN,mix("Monthly fee · %s",fee_text(a->fee)),"ask:%d",d.serial,FEE);
    row();
    if (a->fee) {
        PICK(PLAIN,mix("Paid through · %s",date(a->end)),"ask:%d",d.serial,END);
        row();
        PICK(PLAIN,mix("Grace · %s",grace_text(a->grace)),"ask:%d",d.serial,GRACE_DAYS);
        row();
    } else { key(PLAIN,"Guest code","v:%" N,d.owner); row(); }
    PICK(a->forced ? PLAIN : BAD,a->forced ? "Remove the expired mark" : "Mark as expired","forced",d.serial);
    PICK(a->blocked ? GOOD : BAD,a->blocked ? "Turn on" : "Turn off","blocked",d.serial);
    row();
    key(PLAIN,"‹ Back","c:%" N,d.owner);
}

static void terms(int64_t id)
{
    int rc=begin_terms(id);
    if (rc!=DONE) { failed(rc,0); return; }
    d.touched=true;
    draw_terms();
}

static void onoff(int64_t id,bool off)
{
    int rc=begin_terms(id);
    if (rc!=DONE) { failed(rc,0); return; }
    if (d.old.blocked==off) {
        notice(off ? "This customer is turned off already." : "This customer is turned on already.");
        card(id);
        return;
    }
    d.terms.blocked=off;
    d.step=1;
    draw_terms();
}

/* A new value of the plan. The same as before is no change. */
static void renew(void)
{
    const Terms *a=&d.old,*b=&d.terms;
    if (!b->fee) d.terms.grace=5;
    else if (!a->fee && d.terms.grace<0) d.terms.grace=5;
    d.step=a->fee!=b->fee || a->end!=b->end || (b->fee && a->grace!=b->grace) || a->forced!=b->forced || a->blocked!=b->blocked;
    d.input=SEARCH;
    if (!d.step) notice("That is what it is now.");
    draw_terms();
}

static void finish(int rc,const char *token,const char *what)
{
    if (rc==LOCKED) { failed(rc,0); return; }
    if (rc==DONE && (rc=desk_save(d.owner,token))==LOST) { lost(d.owner); finished(); return; }
    if (rc!=DONE) { notice("%s",unsaved(rc==LOST ? REFUSED : rc)); card(d.owner); return; }
    saved(what,d.owner,d.who);
    after(d.owner);
}

/* ---- Speed ---- */

static void draw_speed(void)
{
    static const char *const priorities[]={"Normal","High","Low"};
    static const int presets[]={10,20,25,50,100,0};
    int64_t now=d.upload ? d.speed.up : d.speed.down;
    bool changed=d.speed.down!=d.had.down || d.speed.up!=d.had.up || d.speed.priority!=d.had.priority,listed=false;
    page_new();
    title("Speed",d.who);
    line("Download","%s",rate_unit(d.speed.down));
    line("Upload","%s",rate_unit(d.speed.up));
    line("Priority","%s",priorities[d.speed.priority%3]);
    say("\nChoose the <b>%s</b>, or type the Mbps.",d.upload ? "upload" : "download");
    if (changed) say("\nPress Save to keep it.");
    for (int i=0;i<6;i++) {
        listed|=now==presets[i];
        PICK(PLAIN,mix("%s%s",now==presets[i] ? "✓ " : "",rate(presets[i])),"v:%d",d.serial,presets[i]);
        if (i==3) row();
    }
    if (!listed) PICK(PLAIN,mix("✓ %" N,now),"v:%" N,d.serial,now);
    row();
    PICK(PLAIN,d.upload ? "Change download" : "Change upload","side",d.serial);
    PICK(PLAIN,"Change priority","prio",d.serial);
    row();
    if (changed) { PICK(GOOD,"Save","ok:%u",d.serial,d.look); row(); }
    key(PLAIN,"‹ Back","c:%" N,d.owner);
}

static void speed(int64_t id)
{
    begin(SPEED,id);
    int rc=who();
    if (rc==DONE) rc=desk_speed(id,&d.had);
    if (rc!=DONE) { failed(rc,0); return; }
    d.speed=d.had;
    d.input=MBIT;
    draw_speed();
}

/* ---- Profile ---- */

static const char *cap_text(int cap) { return cap ? mix("%d",cap) : "Unlimited"; }

static void draw_person(void)
{
    const Details *p=&d.profile;
    page_new();
    if (d.step) {
        title("Change the profile?",d.who);
        if (strcmp(p->name,d.name)) line("Name","%s → %s",html(p->name),html(d.name));
        if (strcmp(p->phone,d.phone)) line("Phone","%s → %s",*p->phone ? html(p->phone) : "none",*d.phone ? html(d.phone) : "none");
        if (p->cap!=d.cap) line("Device limit","%s → %s",cap_text(p->cap),cap_text(d.cap));
        PICK(GOOD,"Confirm","ok:%u",d.serial,d.look);
        row();
        key(PLAIN,"‹ Back","f:%" N,d.owner);
        return;
    }
    title("Profile",mix("%s · %s",*p->name ? p->name : "Unnamed customer",khid(d.owner)));
    if (d.input==NAME) say("Name now: <b>%s</b>\n\nType the new name.",html(p->name));
    else if (d.input==PHONE) {
        say("Phone now: <b>%s</b>\n\nType the new number.",*p->phone ? html(p->phone) : "none");
        if (*p->phone) { PICK(PLAIN,"Remove the number","phone",d.serial); row(); }
    } else if (d.input==CAP) {
        say("Device limit now: <b>%s</b>\n\nChoose, or type a number.",cap_text(p->cap));
        const int caps[]={1,2,3,5,0};
        for (int i=0;i<5;i++) PICK(PLAIN,mix("%s%s",caps[i]==p->cap ? "✓ " : "",cap_text(caps[i])),"cap:%d",d.serial,caps[i]);
        row();
    } else {
        say("Tap what you want to change.");
        PICK(PLAIN,mix("Name · %s",*p->name ? p->name : "none"),"ask:%d",d.serial,NAME);
        row();
        PICK(PLAIN,mix("Phone · %s",*p->phone ? p->phone : "none"),"ask:%d",d.serial,PHONE);
        row();
        PICK(PLAIN,mix("Device limit · %s",cap_text(p->cap)),"ask:%d",d.serial,CAP);
        row();
        key(PLAIN,"‹ Back","c:%" N,d.owner);
        return;
    }
    key(PLAIN,"‹ Back","f:%" N,d.owner);
}

static void person(int64_t id)
{
    begin(PERSON,id);
    int rc=who();
    if (rc!=DONE) { failed(rc,0); return; }
    strcpy(d.name,d.profile.name);
    strcpy(d.phone,d.profile.phone);
    d.cap=d.profile.cap;
    draw_person();
}

static void renew_person(void)
{
    d.step=strcmp(d.name,d.profile.name) || strcmp(d.phone,d.profile.phone) || d.cap!=d.profile.cap;
    d.input=SEARCH;
    if (!d.step) notice("That is what it is now.");
    draw_person();
}

/* The rules of host/payments.js. NULL if the name is good. */
static const char *take_name(const char *text)
{
    if (!*text) return "Type a name.";
    if (letters(text)>50 || strlen(text)>NAME_MOST) return "This name is too long. The most is 50 letters.";
    strcpy(d.name,text);
    return NULL;
}

static const char *take_phone(const char *text)
{
    if (strlen(text)>24) return "This number is too long.";
    if (!*text || strspn(text,"+0123456789 ().-")!=strlen(text)) return "Type the number with digits only.";
    strcpy(d.phone,text);
    return NULL;
}

/* ---- Devices ---- */

static const char *device_name(const char *mac,const char *nick)
{
    return mix("%s · …%.2s:%.2s",*nick ? nick : "No name",mac+8,mac+10);
}

static void devices(int64_t id,int page)
{
    static Device all[DEVICES_MOST];
    static Seen seen[DEVICES_MOST];
    Details p;
    int rc=desk_profile(id,&p),n=0,known=0;
    if (rc!=DONE) { failed(rc,0); return; }
    while (n<DEVICES_MOST && (rc=desk_device(id,n ? all[n-1].id : 0,all+n))==DONE) n++;
    if (rc!=DONE && rc!=GONE) { failed(rc,id); return; }
    if (desk_near(here,HERE_MOST,&here_count)!=DONE) here_count=0;
    if (desk_seen(id,seen,DEVICES_MOST,&known)!=DONE) known=0;
    forget();
    int pages=n ? (n+SHOWN-1)/SHOWN : 1;
    if (page<0 || page>=pages) page=pages-1;
    page_new();
    title("Devices",mix("%s · %d of %s",*p.name ? p.name : "Unnamed customer",n,p.cap ? cap_text(p.cap) : "unlimited"));
    if (!n) say("No device yet.");
    for (int i=page*SHOWN;i<n && i<(page+1)*SHOWN;i++) {
        const Near *near=near_of(all[i].mac);
        const Seen *s=NULL;
        for (int k=0;k<known;k++) if (!strcmp(seen[k].mac,all[i].mac)) s=seen+k;
        say("%d. %s · ",i+1,html(near && *near->name ? near->name : "No name"));
        say("%s · ",mac_text(all[i].mac));
        if (near && near->state==1) say("online");
        else if (!s || s->age<0) say("not seen lately");
        else if (s->age<7200) say("%" N " min ago",s->age/60);
        else if (s->age<172800) say("%" N " hours ago",s->age/3600);
        else say("%" N " days ago",s->age/86400);
        say("\n");
        key(PLAIN,mix("Replace %d",i+1),"rr:%" N ":%" N,id,all[i].id);
        key(BAD,mix("Detach %d",i+1),"rd:%" N ":%" N,id,all[i].id);
        row();
    }
    if (page) key(PLAIN,"‹ Previous","d:%" N ":%d",id,page-1);
    if (page+1<pages) key(PLAIN,"Next ›","d:%" N ":%d",id,page+1);
    row();
    if (!p.cap || n<p.cap) { key(MAIN,"Add device","ra:%" N,id); row(); }
    else say("\nThe device limit is reached. Raise it under Profile to add one.");
    key(PLAIN,"‹ Back","c:%" N,id);
}

/* Devices on the Wi-Fi that belong to nobody. */
static void offers(void)
{
    int n=0;
    if (desk_near(here,HERE_MOST,&here_count)!=DONE) here_count=0;
    for (int state=1;state<=2;state++)
        for (int i=0;i<here_count && n<10;i++) {
            if (here[i].owner || here[i].state!=state) continue;
            PICK(PLAIN,mix("%s%s",device_name(here[i].mac,here[i].name),state==2 ? " · a while ago" : ""),"mac:%s",d.serial,here[i].mac);
            row();
            n++;
        }
    if (!n) say("\nNo unknown device is on the network now. Let the phone join the Wi-Fi and press Refresh.");
    PICK(PLAIN,"Refresh","again",d.serial);
}

static void draw_device(void)
{
    const char *was=*d.previous ? device_name(d.previous,"") : "";
    page_new();
    if (d.step) {
        bool detach=!*d.mac;
        title(detach ? "Detach device?" : *d.previous ? "Replace device?" : "Add device?",d.who);
        if (*d.previous) line(detach ? "Device" : "Old","%s",mac_text(d.previous));
        if (!detach) line(*d.previous ? "New" : "Device","%s%s%s",html(d.nick),*d.nick ? " · " : "",mac_text(d.mac));
        if (detach) say("\nIt loses the internet. Its usage history stays.");
        PICK(detach ? BAD : GOOD,detach ? "Detach" : "Confirm","ok:%u",d.serial,d.look);
        row();
        key(PLAIN,"‹ Back","d:%" N ":0",d.owner);
        return;
    }
    title(*d.previous ? "Replace device" : "Add device",d.who);
    if (*was) say("Instead of %s\n\n",html(was));
    say("Which device? These are on the network now and belong to nobody. You can also type a MAC address.\n");
    offers();
    key(PLAIN,"‹ Back","d:%" N ":0",d.owner);
}

static void device(int64_t id,int64_t which,bool detach)
{
    Device one;
    begin(DEVICE,id);
    int rc=who();
    if (rc==DONE && which) {
        rc=desk_device(id,which-1,&one);
        if (rc==DONE && one.id!=which) rc=GONE;
        if (rc==DONE) strcpy(d.previous,one.mac);
    }
    if (rc!=DONE) { failed(rc,id); return; }
    d.device=which;
    d.step=detach;
    d.input=detach ? SEARCH : MAC;
    draw_device();
}

static void take_mac(const char *mac)
{
    const Near *near=near_of(mac);
    strcpy(d.mac,mac);
    strcpy(d.nick,near ? near->name : "");
}

/* ---- Data usage ---- */

static void usage(int64_t id,int period,int back,bool by_device)
{
    static const char *const names[]={"Day","Week","Month","Year"};
    char token[TOKEN_HEX]="";
    Details p;
    Used sum;
    UsedRow rows[3];
    Device one;
    int count,rc=desk_profile(id,&p);
    if (rc!=DONE) { failed(rc,0); return; }
    if (period<0 || period>3) period=2;
    if (back<0 || back>30000) back=0;
    forget();
    page_new();
    title("Data usage",p.name);
    rc=desk_usage(id,by_device,period,back,token,&sum,rows,&count);
    if (rc==LOCKED) { failed(rc,0); return; }
    if (rc!=DONE) {
        say("No usage is recorded for this time. Counting is switched on the System page of the panel.");
        if (back) key(PLAIN,"Later ›","g:%" N ":%d:%d",id,period,back-1);
        key(PLAIN,"‹ Back","c:%" N,id);
        return;
    }
    say(sum.first==sum.last ? "%s\n\n" : "%s to %s\n\n",date(sum.first),date(sum.last));
    if (!sum.recorded) say("Nothing was counted in this time.\n");
    else {
        line("Download","%s",bytes_text(sum.down));
        line("Upload","%s",bytes_text(sum.up));
        line("Total","%s",bytes_text(sum.total));
        if (sum.recorded<sum.elapsed) say("Counted on %" N " of %" N " days.\n",sum.recorded,sum.elapsed);
    }
    if (by_device) {
        if (desk_near(here,HERE_MOST,&here_count)!=DONE) here_count=0;
        say("\n");
        for (int shown=0;rc==DONE && count && shown<30;) {
            for (int i=0;i<count;i++,shown++) {
                bool now=desk_device(id,rows[i].id-1,&one)==DONE && one.id==rows[i].id;
                const Near *near=now ? near_of(one.mac) : NULL;
                say("%s: <b>%s</b>\n",now ? html(device_name(one.mac,near ? near->name : "")) : "Earlier device",bytes_text(rows[i].used.total));
            }
            if (!*token) break;
            rc=desk_usage(id,true,period,back,token,&sum,rows,&count);
        }
    }
    const char *kind=by_device ? "gd" : "g";
    for (int i=0;i<4;i++) key(PLAIN,mix("%s%s",i==period ? "✓ " : "",names[i]),"%s:%" N ":%d:0",kind,id,i);
    row();
    if (sum.first>20200101) key(PLAIN,"‹ Earlier","%s:%" N ":%d:%d",kind,id,period,back+1);
    if (back) key(PLAIN,"Later ›","%s:%" N ":%d:%d",kind,id,period,back-1);
    key(PLAIN,by_device ? "In total" : "By device","%s:%" N ":%d:%d",by_device ? "g" : "gd",id,period,back);
    row();
    key(PLAIN,"‹ Back","c:%" N,id);
}

/* ---- Guest code ---- */

static void draw_code(void)
{
    page_new();
    title(d.step ? "Change the guest code?" : "Guest code",d.who);
    if (d.step) {
        line("Code","%s → %s",*d.had_code ? d.had_code : "none",*d.code ? d.code : "none");
        PICK(GOOD,"Confirm","ok:%u",d.serial,d.look);
        row();
        key(PLAIN,"‹ Back","v:%" N,d.owner);
        return;
    }
    line("Code","%s",*d.had_code ? d.had_code : "none");
    say("\nA new device that enters it on the customer page is added to this customer. Type your own code of 4 to 6 letters or numbers, or choose:");
    PICK(MAIN,"New code","new",d.serial);
    if (*d.had_code) PICK(BAD,"Remove","none",d.serial);
    row();
    key(PLAIN,"‹ Back","c:%" N,d.owner);
}

static void guest(int64_t id)
{
    Terms t;
    begin(CODE,id);
    int rc=who();
    if (rc==DONE) rc=desk_terms(id,&t);
    if (rc==DONE) rc=desk_codes(id,d.had_code);
    if (rc!=DONE) { failed(rc,id); return; }
    if (t.fee) { notice("Only a free customer can have a guest code."); card(id); return; }
    d.input=GUEST;
    draw_code();
}

static bool random_code(void)
{
    /* Without 0, 1, I, L and O, which are easy to mix up. */
    static const char signs[]="ABCDEFGHJKMNPQRSTUVWXYZ23456789";
    for (int n=0;n<6;) {
        unsigned char b;
        if (RAND_bytes(&b,1)!=1) return false;
        if (b<248) d.code[n++]=signs[b%31];
    }
    d.code[6]=0;
    return true;
}

static bool take_code(const char *text)
{
    size_t n=0;
    for (;*text;text++) {
        char c=*text;
        if (c==' ' || c=='-') continue;
        if (c>='a' && c<='z') c=(char)(c-32);
        if (n==6 || !((c>='A' && c<='Z') || (c>='0' && c<='9'))) return false;
        d.code[n++]=c;
    }
    d.code[n]=0;
    return n>=4;
}

static void save_code(void)
{
    int result=0,rc=desk_code(d.owner,d.code,&result);
    if (rc==LOCKED) { failed(rc,0); return; }
    if (rc==LOST) { lost(d.owner); finished(); return; }
    if (rc!=DONE || result!=1) {
        notice("%s",rc!=DONE ? unsaved(rc) : result==2 ? "Another customer has this code. Choose a different one." : "Only a free customer can have a guest code.");
        guest(d.owner);
        return;
    }
    saved(*d.code ? mix("Guest code %s saved",d.code) : "Guest code removed",d.owner,d.who);
    after(d.owner);
}

/* ---- Delete ---- */

static void closing(int64_t id)
{
    begin(CLOSING,id);
    int rc=who();
    if (rc==DONE) rc=desk_close(id,d.profile.version,&d.closing);
    if (rc!=DONE) { failed(rc,id); return; }
    const Closing *c=&d.closing;
    d.input=KHID;
    page_new();
    title("Delete customer?",NULL);
    say("%s · %s\n\nRemoves the name, phone and %d device%s. ",html(*d.who ? d.who : "Unnamed customer"),khid(id),c->devices,c->devices==1 ? "" : "s");
    if (c->credit) say("The credit of %s is given up. ",taka(c->credit));
    say("The plan is paid through %s. The payments stay in the records.\n\n%s\n\nTo delete, type <b>%s</b>.",date(c->end),
        c->copy ? c->copy==2 ? "A backup is saved first, and the oldest one goes." : "A backup is saved first." : "The last backup already holds everything.",khid(id));
    key(PLAIN,"Cancel","c:%" N,id);
}

static void close_now(void)
{
    Closing again;
    const Closing *c=&d.closing;
    int rc=desk_close(d.owner,d.profile.version,&again);
    if (rc==LOCKED) { failed(rc,0); return; }
    if (rc==DONE && (again.devices!=c->devices || again.receipts!=c->receipts || again.end!=c->end || again.credit!=c->credit)) rc=REFUSED;
    if (rc==DONE && (rc=desk_closed(again.token))==LOST) { lost(0); finished(); return; }
    if (rc!=DONE) {
        notice(rc==FULL ? "Nothing was deleted. The backup could not be saved, the storage may be full." : "Nothing was deleted. The details changed meanwhile.");
        card(d.owner);
        return;
    }
    page_new();
    say("✅ <b>Customer deleted</b>\n%s · %s\n\nTo undo this, restore Backup 1 in the panel.",html(d.who),khid(d.owner));
    key(PLAIN,"Menu","h");
    finished();
    ui.listed=false;
}

/* ---- Add customer ---- */

static void draw_new(void)
{
    page_new();
    if (d.input==SEARCH) {
        title("Check the new customer",NULL);
        line("Name","%s",html(d.name));
        line("Phone","%s",*d.phone ? html(d.phone) : "none");
        line("Monthly fee","%s",fee_text(d.terms.fee));
        if (d.terms.fee) {
            line("Paid through","%s",date(d.terms.end));
            line("Grace","%s",grace_text(d.terms.grace));
        }
        if (*d.mac) line("Device","%s%s%s",html(d.nick),*d.nick ? " · " : "",mac_text(d.mac));
        else line("Device","none");
        PICK(GOOD,"Add customer","ok:%u",d.serial,d.look);
        row();
        if (d.terms.fee) {
            PICK(PLAIN,"Change date","ask:%d",d.serial,END);
            PICK(PLAIN,"Change grace","ask:%d",d.serial,GRACE_DAYS);
            row();
        }
        key(PLAIN,"Cancel","h");
        return;
    }
    title("Add customer",NULL);
    if (d.input==NAME) say("1 of 4\nFull name?");
    else if (d.input==PHONE) {
        say("2 of 4\nPhone number of %s?",html(d.name));
        PICK(PLAIN,"Skip","skip",d.serial);
    } else if (d.input==FEE) {
        const int fees[]={500,700,1000,0};
        say("3 of 4\nMonthly fee? Choose or type an amount.");
        for (int i=0;i<4;i++) { PICK(PLAIN,fee_text(fees[i]),"fee:%d",d.serial,fees[i]); if (i==2) row(); }
    } else if (d.input==MAC) {
        say("4 of 4\nWhich device? These are on the network now and belong to nobody. You can also type a MAC address.\n");
        offers();
        PICK(PLAIN,"Skip","skip",d.serial);
    } else if (d.input==END) say("Paid through now: <b>%s</b>\n\nType the date, for example 25/1/2027.",date(d.terms.end));
    else {
        const int days[]={0,3,5,7,10,-1};
        say("How long does the internet stay on after the paid through date? Choose, or type the days.");
        for (int i=0;i<6;i++) { PICK(PLAIN,grace_text(days[i]),"grace:%d",d.serial,days[i]); if (i==2) row(); }
        row();
    }
    if (d.input==END || d.input==GRACE_DAYS) PICK(PLAIN,"‹ Back","ask:%d",d.serial,SEARCH);
    else key(PLAIN,"Cancel","h");
}

static void add_customer(void)
{
    begin(NEW,0);
    int rc=who();
    if (rc!=DONE) { failed(rc,0); return; }
    int today=d.profile.today;
    d.cap=d.profile.cap;
    d.terms=(Terms){.end=day_shift(month_shift(today,1,today%100),-1),.grace=5};
    d.input=NAME;
    draw_new();
}

static void create(void)
{
    char token[TOKEN_HEX];
    int64_t id=0;
    const char *trouble=NULL;
    int rc=desk_profile(0,&d.profile);
    if (rc==DONE) rc=desk_review_person(0,d.profile.version,d.cap,d.terms.fee,(int)d.terms.end,d.terms.fee ? d.terms.grace : 5,d.phone,d.name,token,&id);
    if (rc==LOCKED) { failed(rc,0); return; }
    if (rc==DONE && (rc=desk_save(id,token))==LOST) { lost(0); finished(); return; }
    if (rc!=DONE) {
        notice("%s",rc==REFUSED ? "Nothing was saved. Check the name for unusual signs." : unsaved(rc==LOST ? REFUSED : rc));
        draw_new();
        return;
    }
    if (*d.mac) {
        Details p;
        rc=desk_profile(id,&p);
        if (rc==DONE) rc=desk_review_device(id,p.version,0,"",d.mac,token);
        if (rc==DONE) rc=desk_save(id,token);
        if (rc!=DONE) trouble="The device was not added. It may belong to another customer.";
    }
    saved("Customer added",id,d.name);
    if (d.terms.fee) say("\nInternet until %s",date(d.terms.end));
    if (trouble) say("\n\n⚠️ %s",trouble);
    if (trouble || !*d.mac) { key(PLAIN,"Add device","ra:%" N,id); row(); }
    key(MAIN,"Open customer","c:%" N,id);
    key(PLAIN,"Add another","+");
    row();
    key(PLAIN,"Menu","h");
    finished();
}

/* ---- What is pressed and typed ---- */

static void draw(void)
{
    switch (d.form) {
    case PAYMENT: draw_payment(); break;
    case REVERSAL: draw_reversal(); break;
    case LATER: draw_later(); break;
    case TERMS: draw_terms(); break;
    case SPEED: draw_speed(); break;
    case PERSON: draw_person(); break;
    case DEVICE: draw_device(); break;
    case CODE: draw_code(); break;
    case NEW: draw_new(); break;
    case CLOSING: closing(d.owner); break;
    default: home();
    }
}

static void confirm(void)
{
    char token[TOKEN_HEX]="";
    int rc;
    switch (d.form) {
    case PAYMENT: case REVERSAL: settle(); break;
    case LATER: agree(); break;
    case TERMS: {
        bool off=d.terms.blocked && !d.old.blocked,on=!d.terms.blocked && d.old.blocked;
        if (!d.step) { draw(); break; }
        rc=desk_review_terms(d.owner,&d.terms,token);
        finish(rc,token,off ? "Turned off" : on ? "Turned on" : "Plan saved");
        break;
    }
    case SPEED:
        rc=desk_review_speed(d.owner,&d.speed,token);
        finish(rc,token,"Speed saved");
        break;
    case PERSON:
        if (!d.step) { draw(); break; }
        rc=desk_review_person(d.owner,d.profile.version,d.cap,0,0,0,d.phone,d.name,token,NULL);
        if (rc==REFUSED) {
            notice("Nothing was saved. The device limit cannot be below the devices of the customer. If it is not, the details changed meanwhile.");
            person(d.owner);
            break;
        }
        strcpy(d.who,d.name);
        finish(rc,token,"Profile saved");
        break;
    case DEVICE:
        if (!d.step) { draw(); break; }
        rc=desk_review_device(d.owner,d.profile.version,d.device,d.previous,d.mac,token);
        if (rc==REFUSED) {
            notice("Nothing was saved. This device may belong to another customer, or the device limit is reached.");
            devices(d.owner,0);
            break;
        }
        finish(rc,token,!*d.mac ? "Device detached" : *d.previous ? "Device replaced" : "Device added");
        break;
    case CODE: if (d.step) save_code(); else draw(); break;
    case NEW: if (d.input==SEARCH) create(); else draw(); break;
    default: draw();
    }
}

static void take_fee(int64_t fee)
{
    d.terms.fee=fee;
    if (d.form==TERMS) renew();
    else { d.input=MAC; draw_new(); }
}

static void take_end(int day)
{
    d.terms.end=day;
    if (d.form==TERMS) renew();
    else { d.input=SEARCH; draw_new(); }
}

static void take_grace(int64_t days)
{
    d.terms.grace=days;
    if (d.form==TERMS) renew();
    else { d.input=SEARCH; draw_new(); }
}

/* Whether the form asks for this value now, so that an old button of the same
 * form cannot change something else. */
static void press(const char *what,const char *arg)
{
    static const char *const methods[]={"Cash","bKash","Nagad","Bank","Other"};
    int n=atoi(arg);
    char mac[13];
#define IS(name) !strcmp(what,name)
    if (IS("ok")) {
        if (strtoul(arg,NULL,10)==d.look) { confirm(); return; }
        notice("This changed just before you pressed. Look at it again.");
        draw();
        return;
    }
    d.look++;
    if (d.form==NOTHING) home();
    else if (d.form==PAYMENT && IS("m") && n>0 && n<=120) {
        d.input=AMOUNT;
        int rc=price(n);
        if (rc!=DONE) notice("%s",rc==REFUSED ? "The account changed meanwhile. Go back and open it again." : "The router did not answer. Try again.");
        draw();
    } else if (d.form==PAYMENT && IS("w") && n>=0 && n<5) { strcpy(d.method,methods[n]); draw(); }
    else if (d.form==PAYMENT && IS("r")) { d.input=REFERENCE; draw(); }
    else if (d.form==PAYMENT && IS("f")) {
        d.waive=!d.waive;
        if (d.months) (void)price(d.months);
        draw();
    } else if (d.form==LATER && IS("d")) { d.until=n; d.touched=true; draw(); }
    else if ((d.form==TERMS || d.form==PERSON || d.form==NEW) && IS("ask")) {
        bool fits=d.form==TERMS ? n==FEE || n==END || n==GRACE_DAYS : d.form==PERSON ? n==NAME || n==PHONE || n==CAP :
            d.input==SEARCH ? n==END || n==GRACE_DAYS : n==SEARCH && (d.input==END || d.input==GRACE_DAYS);
        if (fits) { d.input=(enum Input)n; d.step=0; }
        draw();
    } else if ((d.form==TERMS || d.form==NEW) && IS("fee") && d.input==FEE) take_fee(n);
    else if (d.form==TERMS && IS("end") && d.input==END) take_end(n);
    else if ((d.form==TERMS || d.form==NEW) && IS("grace") && d.input==GRACE_DAYS) take_grace(n);
    else if (d.form==TERMS && IS("forced")) { d.terms.forced=!d.old.forced; renew(); }
    else if (d.form==TERMS && IS("blocked")) { d.terms.blocked=!d.old.blocked; renew(); }
    else if (d.form==SPEED && IS("v") && n>=0 && n<=9999) { if (d.upload) d.speed.up=n; else d.speed.down=n; draw(); }
    else if (d.form==SPEED && IS("side")) { d.upload=!d.upload; draw(); }
    else if (d.form==SPEED && IS("prio")) { d.speed.priority=(d.speed.priority+1)%3; draw(); }
    else if (d.form==PERSON && IS("phone") && d.input==PHONE) { *d.phone=0; renew_person(); }
    else if (d.form==PERSON && IS("cap") && d.input==CAP) { d.cap=n; renew_person(); }
    else if ((d.form==DEVICE || d.form==NEW) && d.input==MAC && IS("mac") && read_mac(arg,mac)) {
        take_mac(mac);
        if (d.form==DEVICE) d.step=1;
        d.input=SEARCH;
        draw();
    } else if (d.form==NEW && IS("skip") && (d.input==PHONE || d.input==MAC)) {
        if (d.input==PHONE) *d.phone=0;
        d.input=d.input==PHONE ? FEE : SEARCH;
        draw();
    } else if (d.form==CODE && IS("new") && random_code()) { d.step=1; draw(); }
    else if (d.form==CODE && IS("none")) { *d.code=0; d.step=1; draw(); }
    else draw();
#undef IS
}

/* True if the text belonged to the form. */
static bool fill(const char *text)
{
    int64_t n=0;
    int day=0;
    char mac[13];
    const char *wrong=NULL;
    switch (d.input) {
    case AMOUNT:
        if (!read_whole(text,99999999,&n) || !n) return false;
        d.amount=n;
        d.months=0;
        break;
    case REFERENCE:
        if (strlen(text)>REFERENCE_MOST) wrong="This reference is too long.";
        else {
            strcpy(d.reference,text);
            d.input=AMOUNT;
        }
        break;
    case UNTIL:
        if (!read_date(text,d.profile.today,&day)) return false;
        if (day<d.profile.today || day_between(d.profile.today,day)>366) wrong="Choose a day from today to one year ahead.";
        else { d.until=day; d.touched=true; }
        break;
    case FEE:
        if (read_whole(text,999999,&n)) { take_fee(n); return true; }
        wrong="Type whole taka, for example 600. 0 means free.";
        break;
    case END:
        if (read_date(text,d.profile.today,&day)) { take_end(day); return true; }
        wrong="Type a date like 25/1/2027.";
        break;
    case GRACE_DAYS:
        if (read_whole(text,9999,&n)) { take_grace(n); return true; }
        wrong="Type the days as a number, for example 5.";
        break;
    case MBIT:
        if (!read_whole(text,9999,&n) || !n) return false;
        if (d.upload) d.speed.up=n;
        else d.speed.down=n;
        break;
    case MAC:
        if (read_mac(text,mac)) {
            take_mac(mac);
            if (d.form==DEVICE) d.step=1;
            d.input=SEARCH;
        } else wrong="This is no MAC address. It has 12 signs, like A4:C3:F0:12:7A:10.";
        break;
    case NAME:
        if (!(wrong=take_name(text))) {
            if (d.form==PERSON) { renew_person(); return true; }
            d.input=PHONE;
        }
        break;
    case PHONE:
        if (!(wrong=take_phone(text))) {
            if (d.form==PERSON) { renew_person(); return true; }
            d.input=FEE;
        }
        break;
    case CAP:
        if (read_whole(text,999,&n)) { d.cap=(int)n; renew_person(); return true; }
        wrong="Type a number from 0 to 999. 0 means unlimited.";
        break;
    case KHID:
        if (read_khid(text,false)==d.owner) { close_now(); return true; }
        notice("Nothing was deleted. That was not %s.",khid(d.owner));
        card(d.owner);
        return true;
    case GUEST:
        if (take_code(text)) { d.step=1; break; }
        wrong="A code has 4 to 6 letters or numbers.";
        break;
    default: return false;
    }
    if (wrong) notice("%s",wrong);
    draw();
    return true;
}

static void write_text(const char *raw)
{
    char text[600];
    typed(text,sizeof text,raw);
    if (*text=='/') {
        if (!strncmp(text,"/add",4)) add_customer();
        else home();
        return;
    }
    if (alive()) {
        d.at=moment();
        d.look++;
        if (fill(text)) return;
    }
    if (!*text) { home(); return; }
    typed(ui.query,sizeof ui.query,text);
    list(FOUND,0);
}

/* data is letters, then numbers behind colons. */
static void press_button(const char *data)
{
    char what[16]="";
    int64_t v[3]={0};
    if (*data=='~') {
        char *end;
        unsigned long serial=strtoul(data+1,&end,10);
        if (serial && serial==ui.done) { ui.keep=true; return; }
        if (!alive() || serial!=d.serial || *end!=':') {
            int64_t owner=serial==d.serial ? d.owner : 0;
            notice("This was open for too long or in an older message, so nothing was changed.");
            forget();
            if (owner) card(owner);
            else home();
            return;
        }
        d.at=moment();
        size_t n=strcspn(++end,":");
        if (n>=sizeof what) return;
        memcpy(what,end,n);
        press(what,end[n] ? end+n+1 : "");
        return;
    }
    size_t n=strcspn(data,":");
    if (n<sizeof what) memcpy(what,data,n);
    data+=n;
    for (int i=0;i<3 && *data==':';i++) {
        char *end;
        v[i]=strtoll(data+1,&end,10);
        if (v[i]<0) v[i]=0;
        data=end;
    }
#define IS(name) !strcmp(what,name)
    if (IS("l") && v[0]<=FOUND) list((enum Filter)v[0],(int)(v[1]%PEOPLE_MOST));
    else if (IS("+")) add_customer();
    else if (IS("q")) claims(v[0]);
    else if (!v[0]) home();
    else if (IS("c")) card(v[0]);
    else if (IS("m")) more(v[0]);
    else if (IS("p")) payment(v[0]);
    else if (IS("y")) history(v[0],v[1]);
    else if (IS("z")) correction(v[0],v[1]);
    else if (IS("u")) reversal(v[0],v[1]);
    else if (IS("n")) later(v[0]);
    else if (IS("qy") || IS("qn")) claim_answer(IS("qy"),v[0],v[1],v[2]);
    else if (IS("a")) terms(v[0]);
    else if (IS("b")) onoff(v[0],v[1]);
    else if (IS("s")) speed(v[0]);
    else if (IS("f")) person(v[0]);
    else if (IS("d")) devices(v[0],(int)(v[1]%DEVICES_MOST));
    else if (IS("ra")) device(v[0],0,false);
    else if (IS("rr") && v[1]) device(v[0],v[1],false);
    else if (IS("rd") && v[1]) device(v[0],v[1],true);
    else if (IS("g") || IS("gd")) usage(v[0],(int)(v[1]%4),(int)(v[2]%30001),IS("gd"));
    else if (IS("v")) guest(v[0]);
    else if (IS("x")) closing(v[0]);
    else home();
#undef IS
}

/* ---- To and from Telegram ---- */

/* rest is made by page_json, or NULL. made takes the number of a new message. */
__attribute__((format(printf,4,5))) static bool post(const char *method,const char *rest,int64_t *made,const char *format,...)
{
    static char body[32000];
    const char *reply;
    va_list args;
    va_start(args,format);
    size_t n=1+(size_t)vsnprintf(body+1,1000,format,args);
    va_end(args);
    *body='{';
    if (n>=1000) return false;
    if (snprintf(body+n,sizeof body-n,"%s%s}",rest ? "," : "",rest ? rest : "")>=(int)(sizeof body-n)) return false;
    int status=telegram_call(method,body,POST_SECONDS,NULL,&reply);
    const char *all=json_open(reply);
    if (made) json_number(json_get(json_get(all,"result"),"message_id"),made);
    if (status==200) return true;
    char why[200];
    return status==400 && json_text(json_get(all,"description"),why,sizeof why) && strstr(why,"message is not modified");
}

/* The page takes the place of the last one. After something typed it goes
 * below that, and the old one goes away, so that only one menu is there. */
static void show(bool below)
{
    const char *page=page_json();
    if (!page) {
        page_new();
        say("This is too long to show here. Use the panel for it.");
        key(PLAIN,"Menu","h");
        page=page_json();
    }
    int64_t old=ui.message,made=0;
    if (!below && old && post("editMessageText",page,NULL,"\"chat_id\":%" N ",\"message_id\":%" N,ui.chat,old)) return;
    if (!post("sendMessage",page,&made,"\"chat_id\":%" N ",\"disable_notification\":true",ui.chat) || !made) return;
    ui.message=made;
    if (old) post("deleteMessage",NULL,NULL,"\"chat_id\":%" N ",\"message_id\":%" N,ui.chat,old);
}

/* Somebody writes while a code waits. */
static void link_account(int64_t account,const char *first,const char *raw)
{
    char text[64],code[BOT_CODE+1],name[BOT_NAME];
    size_t n=0;
    int result=0;
    typed(text,sizeof text,raw);
    bool digits=*text;
    for (const char *s=text;*s;s++) {
        if (*s==' ' || *s=='-') continue;
        if (*s<'0' || *s>'9' || n==BOT_CODE) { digits=false; break; }
        code[n++]=*s;
    }
    typed(name,sizeof name,first);
    page_new();
    if (!digits || n!=BOT_CODE) {
        say("Send the 6 digits that the panel shows on its System page.");
        show(true);
        return;
    }
    int rc=desk_link(code,account,*name ? name : "Telegram",&result);
    if (rc==DONE && result==1) {
        say("✅ <b>Linked</b>\nThis bot now answers only you.");
        key(MAIN,"Open menu","h");
    } else if (rc==DONE && result==2) say("That code is not right. Look at the panel again.");
    else say("There is no code now. Make a new one on the System page of the panel.");
    show(true);
}

bool screens_update(const char *update,const BotLink *link,int64_t wall)
{
    const char *press=json_get(update,"callback_query"),*message=press ? json_get(press,"message") : json_get(update,"message");
    const char *from=json_get(press ? press : message,"from"),*chat=json_get(message,"chat");
    char kind[16],text[4*4096+1]="",name[256]="",id[64]="",data[72]="";
    int64_t account,room,number=0;
    if (!json_number(json_get(from,"id"),&account) || account<1 || json_true(json_get(from,"is_bot")) || !json_number(json_get(chat,"id"),&room) ||
        !json_text(json_get(chat,"type"),kind,sizeof kind) || strcmp(kind,"private") || room!=account) return true;
    ui.ended=ui.keep=false;
    if (!link->owner) {
        /* Before the link it only speaks while the panel shows a code. */
        if (press || !*link->code || wall>=link->until || !json_text(json_get(message,"text"),text,sizeof text)) return true;
        json_text(json_get(from,"first_name"),name,sizeof name);
        int64_t last=ui.chat==room ? ui.message : 0;
        screens_forget();
        ui.chat=room;
        ui.message=last;
        link_account(account,name,text);
        return true;
    }
    if (account!=link->owner) return true;
    ui.chat=room;
    if (press) {
        json_text(json_get(press,"id"),id,sizeof id);
        if (json_number(json_get(message,"message_id"),&number)) ui.message=number;
        if (json_text(json_get(press,"data"),data,sizeof data)) press_button(data);
        else home();
        if (!ui.keep) show(false);
        /* Ends the waiting sign on the button. */
        if (*id && strspn(id,"0123456789")==strlen(id)) post("answerCallbackQuery",NULL,NULL,"\"callback_query_id\":\"%s\"",id);
    } else {
        if (json_text(json_get(message,"text"),text,sizeof text)) write_text(text);
        else {
            notice("Only text works here.");
            home();
        }
        show(true);
    }
    return !ui.ended;
}
