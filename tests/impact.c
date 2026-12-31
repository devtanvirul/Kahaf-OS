#define _GNU_SOURCE
#include "../backend/impact.h"
#include "../backend/snapshot.h"
#include "../backend/registry.h"
#include "../policy/payment_note.h"
#include "../policy/rates.h"
#include <assert.h>
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>

static void sql(sqlite3 *db,const char *query)
{
    assert(!sqlite3_exec(db,query,NULL,NULL,NULL));
}

int main(int argc,char **argv)
{
    assert(argc==2 && !mkdir(argv[1],0700) && !chdir(argv[1]));
    umask(0077);
    sqlite3 *db=NULL,*candidate=NULL;
    LedgerReview *r=NULL;
    LedgerImpact v;
    const char *path="restore/ledger.db";
    assert(!store_open("live.db",true,&db));
    Plan plan={20260131,31,5,500,0,false,false};
    assert(!store_create(db,1,plan) && !registry_upgrade(db));
    assert(!note_init(db) && !rates_init(db));
    sql(db,"CREATE TABLE portal_settings(id INTEGER PRIMARY KEY,revision INTEGER,payload TEXT) STRICT;"
           "INSERT INTO portal_settings VALUES(1,1,'বার্তা');"
           "CREATE TABLE portal_ack(owner INTEGER,paid_through INTEGER,seen_day INTEGER,"
           "PRIMARY KEY(owner,paid_through)) STRICT,WITHOUT ROWID;"
           "INSERT INTO portal_ack VALUES(1,20260131,20260201)");
    Entry e;
    assert(!store_apply(db,1,0,10,20260131,PAY,1250,AUTO,&e));
    sql(db,"INSERT INTO device VALUES(1,1,'02AB00000001');"
           "INSERT INTO payment_note VALUES(1,1,2,'বাংলা');"
           "INSERT INTO customer_rates VALUES(1,1,20260131,12,6,1)");
    assert(!ledger_snapshot(db,"saved") && !ledger_recover(db,"saved","restore"));
    assert(ledger_review_open("live.db","live.db",&r)==BAD_INPUT && !r);
    assert(!ledger_review_open("live.db",path,&r));
    assert(ledger_review_check(r)==BAD_INPUT);
    assert(!ledger_review_read(r,&v) && !v.ledger.changed && v.current_taka==1250 &&
           v.current_taka==v.candidate_taka && !v.receipts.added && !v.receipts.removed);
    assert(!ledger_review_check(r) && ledger_review_read(r,&v)==BAD_INPUT);
    assert(!store_apply(db,1,1,11,20260131,CORRECT,500,AUTO,&e));
    assert(ledger_review_check(r)==STALE && ledger_review_check(r)==BAD_INPUT);
    ledger_review_close(r);
    sql(db,"UPDATE portal_settings SET revision=2,payload='পরিবর্তন';"
           "UPDATE portal_ack SET seen_day=20260202;"
           "INSERT INTO portal_ack VALUES(1,20260228,20260301);"
           "UPDATE device SET mac=NULL WHERE id=1;"
           "INSERT INTO device VALUES(9007199254740993,1,'02AB00000002');"
           "UPDATE customer SET name='পরীক্ষা' WHERE id=1;"
           "UPDATE payment_note SET reference='রসিদ' WHERE id=1;"
           "INSERT INTO customer_rates VALUES(1,2,20260131,9,4,1)");
    assert(!ledger_review_open("live.db",path,&r) && !ledger_review_read(r,&v));
    assert(v.settings.changed==1 && v.ack.changed==1 && v.ack.removed==1);
    assert(v.current_taka==500 && v.candidate_taka==1250 && v.ledger.removed==1 &&
           v.receipts.added==1 && v.receipts.removed==1 && v.notes.changed==1 &&
           v.devices.changed==1 && v.devices.removed==1 && v.customers.changed==1 &&
           v.rates.removed==1 && !v.rates.added && !ledger_review_check(r));
    ledger_review_close(r);
    /* Notes, corrections and names count too. A copy from before the first one has no table for them. */
    sql(db,"BEGIN;" CARD_SCHEMA ";" LABEL_SCHEMA ";"
           "INSERT INTO main.customer_card VALUES(1,1,20260131,0,'','','','নোট');"
           "INSERT INTO main.device_label VALUES('02AB00000001','Phone'),('02AB00000002','TV');COMMIT");
    assert(!ledger_review_open("live.db",path,&r) && !ledger_review_read(r,&v));
    assert(v.notes.changed==1 && v.notes.removed==1 && !v.notes.added && v.settings.changed==1 && v.settings.removed==2);
    ledger_review_close(r);
    assert(!store_open(path,false,&candidate));
    sql(candidate,LABEL_SCHEMA ";INSERT INTO device_label VALUES('02AB00000000','Old'),('02AB00000002','Box')");
    assert(!ledger_review_open("live.db",path,&r) && !ledger_review_read(r,&v));
    assert(v.settings.added==1 && v.settings.removed==1 && v.settings.changed==2);
    ledger_review_close(r);
    sql(candidate,"DROP TABLE device_label");
    sql(db,"DROP TABLE main.device_label;DROP TABLE main.customer_card");
    assert(!ledger_review_open("live.db",path,&r) && !ledger_review_read(r,&v));
    assert(!store_apply(candidate,1,1,11,20260131,UNDO,0,AUTO,&e));
    assert(ledger_review_check(r)==STALE);
    ledger_review_close(r);
    assert(!ledger_review_open("live.db",path,&r) && !ledger_review_read(r,&v));
    assert(v.current_taka==500 && !v.candidate_taka && v.ledger.changed==1 &&
           v.receipts.removed==1 && !v.receipts.added);
    /* A deleted customer comes back with the copy. One deleted in the copy
     * goes, and one that is deleted on both sides or known only as deleted is
     * neither. */
    sql(db,"PRAGMA foreign_keys=OFF;INSERT INTO customer(id,name,phone,cap) VALUES(2,'Later','',2),(3,'Gone','',2)");
    sql(db,"UPDATE customer SET name='',phone='',retired=1 WHERE id IN (1,3)");
    ledger_review_close(r);
    assert(!ledger_review_open("live.db",path,&r) && !ledger_review_read(r,&v));
    assert(v.customers.added==1 && v.customers.removed==1 && v.customers.changed==1);
    ledger_review_close(r);
    sql(candidate,"UPDATE customer SET name='',phone='',retired=1 WHERE id=1");
    assert(!ledger_review_open("live.db",path,&r) && !ledger_review_read(r,&v));
    assert(!v.customers.added && v.customers.removed==1 && v.customers.changed==1);
    assert(!sqlite3_close(candidate));
    assert(!rename(path,"restore/moved"));
    assert(ledger_review_check(r)==STALE);
    ledger_review_close(r);
    assert(!rename("restore/moved",path));
    assert(!store_open(path,false,&candidate));
    sql(candidate,"DROP TABLE customer_rates");
    assert(!sqlite3_close(candidate));
    assert(!ledger_review_open("live.db",path,&r) && ledger_review_read(r,&v)==BAD_INPUT);
    assert(ledger_review_check(r)==BAD_INPUT);
    ledger_review_close(r);
    assert(!sqlite3_close(db));
    puts("PASS read-only recovery impact, corrected and reversed receipts, stale files and source changes");
}
