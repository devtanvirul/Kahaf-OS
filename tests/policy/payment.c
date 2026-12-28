#include "../../policy/payment.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static const int day=20260228;
static void overdue(sqlite3 *db,Admin *a,const Ticket *t);
static sqlite3 *open_existing(const char *path)
{
    sqlite3 *db=NULL;
    assert(!store_open(path,false,&db));
    return db;
}

static int reject(void *unused)
{
    (void)unused;
    return 1;
}

/* A payment with overdue days: reviewed, saved, repeated and corrected. The ledger keeps its form. */
static void overdue(sqlite3 *db,Admin *a,const Ticket *t)
{
    ChangeSet c={ENROLL,3,0,1,0,20260101,"Late","",NULL,2,{20260131,31,40,500,0,false,false}};
    assert(!registry_change(db,&c));
    PaymentReview r={0};
    Entry out,saved;
    bool duplicate=true;
    assert(payment_prepare(&r,a,t,db,80,day,3,0,PAY,967,(enum Basis)3)==BAD_INPUT);
    assert(!payment_prepare(&r,a,t,db,80,day,3,0,PAY,967,DAILY));
    saved=r.entry;
    assert(saved.months==1 && !saved.account.plan.credit && saved.account.plan.end==20260327);
    assert(!payment_confirm(&r,a,t,db,80,day,3,r.token,&out,&duplicate) && !duplicate);
    assert(!store_confirm(db,&saved,1,20260301,&out,&duplicate) && duplicate && out.basis==AUTO && out.amount==967);
    assert(!store_apply(db,3,1,2,20260302,CORRECT,1467,DAILY,&out) && out.months==2 && !out.account.plan.credit);
    assert(!store_apply(db,3,2,3,20260302,UNDO,0,AUTO,&out) && out.account.plan.end==20260131);
    /* Blocked by hand from 3 March: 31 days count, in memory as in the store. */
    assert(!store_policy(db,3,3,4,20260303,true,false) && !store_policy(db,3,4,5,20260305,true,true));
    assert(!store_latest(db,3,&out) && out.account.cut==20260303 && billing_overdue(&out.account,20260310)==31);
    assert(!store_before(db,3,4,&out) && !out.account.cut && billing_overdue(&out.account,20260310)==38);
    assert(!store_apply(db,3,5,6,20260310,PAY,1017,DAILY,&out) && out.months==1 && !out.account.plan.credit);
}

/* The customer sent the whole bill of yesterday, and the owner confirms today. */
static void yesterday(sqlite3 *db,Admin *a,const Ticket *t)
{
    ChangeSet c={ENROLL,4,0,1,0,20260101,"Evening","",NULL,2,{20260131,31,40,500,0,false,false}};
    assert(!registry_change(db,&c));
    PaymentReview r={0};
    Entry out;
    bool duplicate=true;
    assert(!payment_prepare(&r,a,t,db,80,day,4,0,PAY,950,DAILY));
    assert(!r.entry.months && r.entry.account.plan.credit==950);
    assert(!payment_prepare_of(&r,a,t,db,80,day,20260227,4,0,PAY,950,DAILY));
    assert(r.entry.account.last_day==day && r.entry.months==1 && !r.entry.account.plan.credit && r.entry.account.plan.end==20260327);
    assert(!payment_confirm(&r,a,t,db,80,day,4,r.token,&out,&duplicate) && !duplicate);
    assert(out.amount==950 && out.months==1 && !out.account.cut && !store_latest(db,4,&out) && out.account.plan.end==20260327);
}

static void race(const char *path,const Entry *pending)
{
    int writers=0;
    for (int i=0;i<4;i++) {
        pid_t pid=fork();
        assert(pid>=0);
        if (!pid) {
            sqlite3 *db=open_existing(path);
            Entry out;
            bool duplicate=false;
            assert(!store_confirm(db,pending,1,day,&out,&duplicate));
            assert(out.account.revision==1 && out.amount==625);
            assert(!sqlite3_close(db));
            _exit(duplicate ? 0 : 1);
        }
    }
    for (int i=0;i<4;i++) {
        int status;
        assert(wait(&status)>0 && WIFEXITED(status));
        assert(WEXITSTATUS(status)<=1);
        writers+=WEXITSTATUS(status);
    }
    assert(writers==1);
}

int main(int argc,char **argv)
{
    assert(argc==2);
    sqlite3 *db=NULL;
    assert(!store_open(argv[1],true,&db) && !registry_upgrade(db));
    ChangeSet c={ENROLL,1,0,1,0,day,"Test","",NULL,2,{20260228,28,5,500,0,false,false}};
    assert(!registry_change(db,&c));
    c.customer=2;
    assert(!registry_change(db,&c));
    Admin a={0};
    Ticket t={0};
    Verifier v;
    const char *pw="private test credential";
    PaymentReview r={0};
    Entry out;
    bool duplicate=false;
    unsigned char token[PAYMENT_TOKEN];
    assert(!admin_provision(pw,&v));
    assert(payment_prepare(&r,&a,&t,db,1,day,1,0,PAY,625,AUTO)==FORBIDDEN);
    assert(!admin_login(&a,&v,pw,2,&t));
    assert(!payment_prepare(&r,&a,&t,db,3,day,1,0,PAY,625,AUTO));
    assert(r.entry.account.plan.credit==125 && r.entry.account.plan.end==20260328);
    memcpy(token,r.token,sizeof token);
    token[0]^=1;
    assert(payment_confirm(&r,&a,&t,db,4,day,1,token,&out,&duplicate)==FORBIDDEN);
    token[0]^=1;
    assert(payment_confirm(&r,&a,&t,db,4,day,2,token,&out,&duplicate)==FORBIDDEN);
    Ticket bad=t;
    bad.csrf[1]^=1;
    assert(payment_confirm(&r,&a,&bad,db,4,day,1,token,&out,&duplicate)==FORBIDDEN);
    assert(payment_confirm(&r,&a,&t,db,63,day,1,token,&out,&duplicate)==FORBIDDEN);
    assert(!payment_prepare(&r,&a,&t,db,64,day,1,0,PAY,625,AUTO));
    assert(!admin_login(&a,&v,pw,65,&t));
    assert(payment_confirm(&r,&a,&t,db,66,day,1,r.token,&out,&duplicate)==FORBIDDEN);
    assert(!payment_prepare(&r,&a,&t,db,67,day,1,0,PAY,625,AUTO));
    assert(payment_confirm(&r,&a,&t,db,68,20260301,1,r.token,&out,&duplicate)==STALE);
    assert(!payment_prepare(&r,&a,&t,db,69,day,1,0,PAY,625,AUTO));
    Entry payment=r.entry;
    Entry changed=payment;
    changed.account.plan.credit++;
    assert(store_confirm(db,&changed,1,day,&out,&duplicate)==STALE);
    sqlite3_commit_hook(db,reject,NULL);
    assert(payment_confirm(&r,&a,&t,db,70,day,1,r.token,&out,&duplicate)==DB_ERROR);
    assert(!r.deadline && !sqlite3_close(db));
    db=open_existing(argv[1]);
    assert(!store_latest(db,1,&out) && !out.account.revision);
    assert(!sqlite3_close(db));
    race(argv[1],&payment);
    db=open_existing(argv[1]);
    assert(!store_confirm(db,&payment,1,20260301,&out,&duplicate) && duplicate);
    assert(store_confirm(db,&changed,1,day,&out,&duplicate)==STALE);
    assert(payment_prepare(&r,&a,&t,db,71,day,1,0,PAY,625,AUTO)==STALE);
    assert(!payment_prepare(&r,&a,&t,db,72,day,1,1,CORRECT,1000,AUTO));
    assert(r.entry.base_revision==0 && r.entry.account.plan.end==20260428);
    memcpy(token,r.token,sizeof token);
    assert(!payment_confirm(&r,&a,&t,db,73,day,1,token,&out,&duplicate) && !duplicate);
    assert(payment_confirm(&r,&a,&t,db,74,day,1,token,&out,&duplicate)==FORBIDDEN);
    assert(!payment_prepare(&r,&a,&t,db,75,day,1,2,UNDO,0,AUTO));
    assert(!payment_confirm(&r,&a,&t,db,76,day,1,r.token,&out,&duplicate));
    assert(out.account.plan.end==day && !out.account.plan.credit && out.account.revision==3);
    assert(!store_confirm(db,&payment,1,day,&out,&duplicate) && duplicate && out.account.revision==1);
    assert(!store_latest(db,1,&out) && out.account.revision==3);
    assert(!payment_prepare(&r,&a,&t,db,77,day,1,3,PAY,100,AUTO));
    assert(!store_policy(db,1,3,4,day,true,false));
    assert(payment_confirm(&r,&a,&t,db,78,day,1,r.token,&out,&duplicate)==STALE);
    assert(!payment_prepare(&r,&a,&t,db,79,day,1,4,PAY,500,AUTO));
    c=(ChangeSet){.change=EDIT,.customer=1,.request=2,.expected=1,.day=day,
                  .name="New name",.phone="",.cap=2};
    assert(!registry_change(db,&c));
    assert(payment_confirm(&r,&a,&t,db,79,day,1,r.token,&out,&duplicate)==STALE);
    assert(!store_latest(db,1,&out) && out.account.revision==4);
    assert(!payment_prepare(&r,&a,&t,db,79,day,2,0,PAY,500,AUTO));
    c=(ChangeSet){.change=RETIRE,.customer=2,.request=2,.expected=1,.day=day};
    assert(!registry_change(db,&c));
    assert(payment_confirm(&r,&a,&t,db,80,day,2,r.token,&out,&duplicate)==MISSING);
    payment_clear(&r);
    overdue(db,&a,&t);
    yesterday(db,&a,&t);
    assert(!note_init(db) && !note_init(db));
    PaymentNote note={2,"বাংলা, #1"},loaded;
    assert(note_valid(&note));
    assert(!note_read(db,1,1,&loaded) && !loaded.method && !loaded.reference[0]);
    assert(note_read(db,1,3,&loaded)==MISSING);
    assert(!note_valid(&(PaymentNote){0,"test"}));
    assert(!note_valid(&(PaymentNote){6,"test"}));
    assert(!note_valid(&(PaymentNote){1,"test\n"}));
    assert(!note_valid(&(PaymentNote){1,"\xed\xa0\x80"}));
    assert(!note_valid(&(PaymentNote){1,"\xc0\x80"}));
    assert(!note_valid(&(PaymentNote){1,"\xe2\x80\xae"}));
    PaymentNote limit={1,""};
    memset(limit.reference,'x',65);
    assert(!note_valid(&limit));
    memset(limit.reference,0,sizeof limit.reference);
    for (int i=0;i<64;i++) memcpy(limit.reference+3*i,"ক",3);
    assert(note_valid(&limit));
    assert(!payment_prepare(&r,&a,&t,db,81,day,1,4,PAY,500,AUTO));
    payment=r.entry;
    r.note=note;
    assert(!sqlite3_exec(db,"CREATE TEMP TRIGGER fail_note BEFORE INSERT ON payment_note "
                           "BEGIN SELECT raise(ABORT,'note failure'); END",NULL,NULL,NULL));
    assert(payment_confirm(&r,&a,&t,db,82,day,1,r.token,&out,&duplicate)==DB_ERROR);
    assert(!store_latest(db,1,&out) && out.account.revision==4);
    assert(!sqlite3_close(db));
    db=open_existing(argv[1]);
    assert(!note_init(db));
    assert(!store_confirm_with(db,&payment,2,day,&out,&duplicate,note_save,&note) && !duplicate);
    assert(!store_confirm_with(db,&payment,2,day,&out,&duplicate,note_save,&note) && duplicate);
    assert(!note_read(db,1,5,&loaded) && loaded.method==2 && !strcmp(loaded.reference,note.reference));
    note.method=1;
    assert(store_confirm_with(db,&payment,2,day,&out,&duplicate,note_save,&note)==STALE);
    assert(!store_latest(db,1,&out) && out.account.revision==5);
    puts("PASS atomic receipt metadata, UTF-8, rollback, restart and replay");
    assert(!sqlite3_close(db));
    puts("PASS reviewed payments, expiry, CSRF, rollback, four writers, replay, correction and reversal");
}
