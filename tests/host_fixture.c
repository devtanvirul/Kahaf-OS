#include <stddef.h>
#include <string.h>
#include "../backend/registry.h"
#include <assert.h>
int main(int argc,char **argv)
{
    sqlite3 *db=NULL;
    assert((argc==2 || (argc==3 && !strcmp(argv[2],"--directory"))) && !store_open(argv[1],true,&db));
    assert(!registry_upgrade(db));
    ChangeSet c={ENROLL,1,0,1,0,20260101,"নাদিয়া <img src=x>","01700",NULL,2,
                 {20260131,31,5,500,0,false,false}};
    assert(!registry_change(db,&c));
    c.customer=9007199254740993LL;
    c.name="Second";
    c.plan.fee=0;
    assert(!registry_change(db,&c));
    c=(ChangeSet){.change=ATTACH,.customer=1,.request=2,.expected=1,.day=20260101,
                  .device=11,.mac="02AB00000011"};
    assert(!registry_change(db,&c));
    if (argc==3) {
        for (int i=1;i<=9;i++) {
            ChangeSet extra={ENROLL,9007199254740993LL+i,0,1,0,20260101,
                i==9 ? "Last customer" : "Extra","",NULL,2,
                {20260131,31,5,500,0,false,false}};
            assert(!registry_change(db,&extra));
        }
    }
    assert(!sqlite3_close(db));
}
