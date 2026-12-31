#define BILLING_WRITER
#define main service_main
#include "policy/payment_worker.c"
#undef main
#include <assert.h>
int main(int argc,char **argv) {
    assert(argc==2);
    sqlite3 *db=NULL;
    assert(!store_open(argv[1],true,&db));
    assert(!store_create(db,1,(Plan){20261230,30,6,250,0,0,0}));
    assert(!registry_upgrade(db) && !collection_index(db));
    assert(!store_schedule(db,0,0,20261231,2,30,5));
    Entry e;
    assert(!store_apply(db,1,0,1,20261231,PAY,250,DAILY,&e));
    assert(e.account.plan.end==20270130);
    unsigned char in[24]={0},out[1611]={0};
    encode(in,4,20261201);encode(in+4,4,20261231);
    assert(!statement(db,in,out));
    assert(number(out+1)==250);
    Journal j={.day=20261231,.kind=6,.amount=90,.memo="ISP"};
    assert(!store_journal(db,&j,false) && !store_journal(db,&j,true));
    assert(!statement(db,in,out));
    assert(number(out+113)==90 && out[121]==1 && out[123+28]==6 && number(out+123+29)==90);
    assert(!store_apply(db,1,1,2,20261231,UNDO,0,AUTO,&e));
    memset(out,0,sizeof out);
    assert(!statement(db,in,out) && number(out+1)==0);
    assert(!sqlite3_close(db));
    puts("PASS report receipts, expiry, expense and reversal");
}
