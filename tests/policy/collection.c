#include "../../policy/collection.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static const int day=20260228;
static Ticket ticket;
static Admin admin;
static CollectionPage page;
static CollectionWalk walk;
static sqlite3 *db;
static int read_page(int64_t now,int filter,const unsigned char *token)
{
    return collection_read(db,&admin,&ticket,now,day,0,filter,token,&walk,&page);
}

int main(int argc,char **argv)
{
    assert(argc==2);
    assert(!store_open(argv[1],true,&db) && !registry_upgrade(db));
    assert(!collection_index(db) && !collection_index(db));
    ChangeSet c={ENROLL,1,0,1,0,20260101,"Lab","",NULL,1,{20260131,31,5,500,0,false,false}};
    assert(!registry_change(db,&c));
    c.customer=2;
    assert(!registry_change(db,&c));
    c.customer=3;
    c.plan.fee=0;
    assert(!registry_change(db,&c));
    Verifier v;
    const char *pw="isolated collection test";
    assert(!admin_provision(pw,&v) && !admin_login(&admin,&v,pw,1,&ticket));
    assert(!read_page(2,0,NULL) && !page.count && !page.collected);
    assert(page.free_plans==1 && page.due==2 && !page.credit);
    Entry e;
    assert(!store_apply(db,1,0,1,20260131,PAY,500,AUTO,&e));
    assert(!store_apply(db,1,1,2,20260201,CORRECT,750,AUTO,&e));
    assert(!store_apply(db,1,2,3,20260202,CORRECT,1000,AUTO,&e));
    assert(!store_apply(db,1,3,4,20260202,UNDO,0,AUTO,&e));
    assert(!store_apply(db,1,4,5,20260203,PAY,625,AUTO,&e));
    assert(!store_policy(db,1,5,6,day,false,false));
    assert(!store_apply(db,2,0,1,day,PAY,500,AUTO,&e));
    assert(!read_page(3,0,NULL) && page.more && page.count==3);
    assert(page.rows[0].owner==2 && page.rows[1].revision==5 && page.rows[2].reversed);
    assert(page.collected==1125 && page.credit==125 && !page.due);
    unsigned char token[COLLECTION_TOKEN];
    memcpy(token,walk.token,sizeof token);
    assert(read_page(4,2,token)==STALE && !page.count);
    assert(!read_page(4,0,token) && !page.more && page.count==2);
    assert(page.rows[0].reversed && page.rows[1].reversed && page.collected==1125);
    assert(read_page(4,0,token)==STALE);
    assert(!read_page(5,1,NULL) && !page.more && page.count==2);
    assert(!read_page(6,2,NULL) && !page.more && page.count==3 && page.collected==1125);
    assert(!collection_read(db,&admin,&ticket,7,day,2,0,NULL,&walk,&page));
    assert(page.count==1 && page.rows[0].owner==2);
    assert(!read_page(8,0,NULL));
    memcpy(token,walk.token,sizeof token);
    assert(read_page(68,0,token)==STALE);
    assert(!read_page(69,0,NULL));
    memcpy(token,walk.token,sizeof token);
    assert(!store_apply(db,2,1,2,day,PAY,100,AUTO,&e));
    assert(read_page(70,0,token)==STALE && !page.count);
    assert(!read_page(71,0,NULL));
    memcpy(token,walk.token,sizeof token);
    sqlite3 *other=NULL;
    assert(!store_open(argv[1],false,&other));
    assert(!store_apply(other,2,2,3,day,UNDO,0,AUTO,&e));
    assert(!sqlite3_close(other));
    assert(read_page(72,0,token)==STALE);
    assert(!read_page(73,0,NULL) && page.collected==1125 && page.credit==125);
    assert(!collection_search("lab",db,&admin,&ticket,73,day,0,0,NULL,&walk,&page));
    assert(page.more);
    memcpy(token,walk.token,sizeof token);
    assert(collection_search("other",db,&admin,&ticket,73,day,0,0,token,&walk,&page)==STALE);
    assert(!collection_search("cash",db,&admin,&ticket,73,day,0,0,NULL,&walk,&page));
    assert(!page.count && page.collected==1125);
    assert(!admin_logout(&admin,&ticket,74));
    assert(read_page(75,0,NULL)==FORBIDDEN && !page.count);
    assert(!sqlite3_close(db));
    puts("PASS monthly collections, due and credit, reversal chains, scoped pages and concurrent changes");
}
