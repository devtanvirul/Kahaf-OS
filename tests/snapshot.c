#define _GNU_SOURCE
#include "../backend/snapshot.h"
#include "../backend/registry.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <signal.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include "../policy/payment_note.h"
#include "../policy/rates.h"
#include <sys/stat.h>
#include <unistd.h>

static void sql(sqlite3 *db,const char *query)
{
    assert(!sqlite3_exec(db,query,NULL,NULL,NULL));
}

static void revision(const char *path,unsigned rev)
{
    sqlite3 *db=NULL;
    Entry e;
    assert(!store_open(path,false,&db));
    assert(!store_latest(db,1,&e) && e.account.revision==rev);
    if (rev) assert(e.amount==1250 && e.account.plan.credit==250);
    assert(!sqlite3_close(db));
}

static void reject(sqlite3 *db,const char *name,const char *query)
{
    assert(!ledger_snapshot(db,name));
    char path[96];
    snprintf(path,sizeof path,"%s/ledger.db",name);
    sqlite3 *alter=NULL;
    assert(!store_open(path,false,&alter));
    sql(alter,query);
    assert(!sqlite3_close(alter));
    assert(ledger_recover(db,name,"invalid")!=OK && access("invalid",F_OK));
}

int main(int argc,char **argv)
{
    assert(argc==2 && !mkdir(argv[1],0700) && !chdir(argv[1]));
    sqlite3 *db=NULL,*writer=NULL;
    Plan plan={20260131,31,5,500,0,false,false};
    assert(!store_open("live.db",true,&db));
    assert(!store_create(db,1,plan));
    assert(!ledger_snapshot(db,"v1"));
    assert(!ledger_recover(db,"v1","v1copy"));
    revision("v1copy/ledger.db",0);
    assert(!registry_upgrade(db) && !note_init(db) && !rates_init(db));
    assert(ledger_recover(db,"v1","invalid")!=OK);
    assert(!store_open("live.db",false,&writer));
    sql(writer,"BEGIN IMMEDIATE;UPDATE customer SET name='pending' WHERE id=1");
    assert(!ledger_snapshot(db,"before"));
    assert(ledger_snapshot(writer,"dirty")==BAD_INPUT && access("dirty",F_OK));
    sql(writer,"COMMIT");
    assert(!store_tariff_save(db,0,0,20261231,2));
    assert(!ledger_usable(db,"before"));
    assert(!store_tariff_save(db,0,1,20261231,1));
    Entry e;
    assert(!store_apply(writer,1,0,10,20260131,PAY,1250,AUTO,&e));
    sql(writer,"INSERT INTO payment_note VALUES(1,1,2,'পরীক্ষা');"
               "INSERT INTO customer_rates VALUES(1,1,20260131,12,6,1)");
    assert(!sqlite3_close(writer));
    assert(!ledger_snapshot(db,"paid"));
    assert(ledger_snapshot(db,"before")!=OK);
    assert(!ledger_recover(db,"before","earlier"));
    assert(!ledger_recover(db,"paid","later"));
    assert(ledger_recover(db,"paid","earlier")!=OK);
    revision("earlier/ledger.db",0);
    revision("later/ledger.db",1);
    sqlite3 *copy=NULL;
    Profile p;
    assert(!store_open("earlier/ledger.db",false,&copy));
    assert(!registry_profile(copy,1,&p) && !p.name[0]);
    assert(!sqlite3_close(copy));
    assert(!store_open("later/ledger.db",false,&copy));
    assert(!registry_profile(copy,1,&p) && p.name[0]=='p');
    assert(!sqlite3_close(copy));
    PaymentNote note;
    Rates rates;
    assert(!store_open("later/ledger.db",false,&copy));
    assert(!note_read(copy,1,1,&note) && note.method==2 && !strcmp(note.reference,"পরীক্ষা"));
    assert(!rates_latest(copy,1,&rates) && rates.down==12 && rates.up==6);
    assert(!sqlite3_close(copy));
    struct stat st;
    assert(!stat("paid/ledger.db",&st) && !(st.st_mode&0077));
    assert(ledger_snapshot(db,"../escape")==BAD_INPUT);
    assert(!symlink("paid","link") && ledger_recover(db,"link","invalid")==BAD_INPUT);
    assert(!link("paid/ledger.db","alias") && ledger_recover(db,"paid","invalid")==BAD_INPUT);
    assert(!unlink("alias") && !chmod("paid/ledger.db",0644));
    assert(ledger_recover(db,"paid","invalid")==BAD_INPUT);
    assert(!chmod("paid/ledger.db",0600));
    assert(!symlink("absent","paid/ledger.db-wal"));
    assert(ledger_recover(db,"paid","invalid")==BAD_INPUT && !unlink("paid/ledger.db-wal"));
    reject(db,"wrong","PRAGMA application_id=1");
    reject(db,"future","PRAGMA user_version=999");
    reject(db,"trigger","DROP TRIGGER retired_guard");
    reject(db,"unexpected","CREATE TABLE other(id INTEGER)");
    reject(db,"orphan","PRAGMA foreign_keys=OFF;UPDATE customer SET id=9 WHERE id=1");
    assert(!ledger_snapshot(db,"short") && !truncate("short/ledger.db",92));
    assert(ledger_recover(db,"short","invalid")!=OK && access("invalid",F_OK));
    assert(!store_latest(db,1,&e) && e.account.revision==1);
    assert(!sqlite3_close(db));
    pid_t pid=fork();
    assert(pid>=0);
    if (!pid) {
        struct rlimit limit={512,512};
        assert(!store_open("live.db",false,&db));
        assert(signal(SIGXFSZ,SIG_IGN)!=SIG_ERR && !setrlimit(RLIMIT_FSIZE,&limit));
        assert(ledger_snapshot(db,"too_big")==DB_ERROR);
        assert(!sqlite3_close(db));
        _exit(0);
    }
    int status;
    assert(waitpid(pid,&status,0)==pid && WIFEXITED(status) && !WEXITSTATUS(status));
    assert(access("too_big",F_OK));
    revision("live.db",1);
    revision("paid/ledger.db",1);
    puts("PASS private ledger snapshots, concurrent writer, exact schema, damage rejection and isolated recovery");
}
